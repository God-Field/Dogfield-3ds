#include "pictures.hpp"
#include <algorithm>
#include "net/http_client.hpp"

namespace gf {

static constexpr size_t MOST_TEXTURES = 128; // 16 KB each for cards

/** As large as those of the game. */
static std::pair<int, int> sizeOf(const std::string& key) {
    if (key.starts_with("curses/small/")) return {24, 24};
    if (key.starts_with("curses/")) return {48, 48};
    if (key.starts_with("elements/")) return {20, 20};
    if (key.starts_with("guardians/large/")) return {160, 160};
    if (key.starts_with("guardians/medium/")) return {64, 52};
    if (key.starts_with("guardians/small/")) return {25, 20};
    return {64, 64};
}

static bool isPicture(const std::string& key) {
    for (const char* folder : {"/", "items/", "curses/", "elements/", "guardians/"}) if (key.starts_with(folder)) return true;
    return false;
}

Pictures::Pictures() {
    LightLock_Init(&lock_);
    LightEvent_Init(&wake_, RESET_ONESHOT);
}

Pictures::~Pictures() { shutdown(); }

void Pictures::shutdown() {
    isOver_.store(true);
    LightEvent_Signal(&wake_);
    if (thread_) {
        threadJoin(thread_, U64_MAX);
        threadFree(thread_);
        thread_ = nullptr;
    }
    for (auto& [key, picture] : pictures_) retire(picture);
    pictures_.clear();
    for (auto& [frame, texture] : retired_) C3D_TexDelete(texture.get());
    retired_.clear();
}

void Pictures::retire(Picture& picture) {
    if (picture.texture) retired_.emplace_back(frame_, std::move(picture.texture));
    picture.state = Picture::Wanted;
}

void Pictures::setServer(const std::string& url) {
    LightLock_Lock(&lock_);
    server_ = url;
    ++generation_;
    for (auto& [key, picture] : pictures_) retire(picture);
    pictures_.clear();
    LightLock_Unlock(&lock_);
}

Pictures::Picture* Pictures::find(const std::string& key) {
    if (server_.empty() || isOver_.load() || !isPicture(key)) return nullptr;
    LightLock_Lock(&lock_);
    const auto [found, isNew] = pictures_.try_emplace(key);
    Picture& picture = found->second;
    picture.usedAt = frame_;
    const bool isWanted = picture.state == Picture::Wanted;
    LightLock_Unlock(&lock_);
    if (isNew && !thread_) thread_ = threadCreate([](void* self) { static_cast<Pictures*>(self)->run(); }, this, 64 * 1024, 0x3A, -1, false);
    if (isWanted) LightEvent_Signal(&wake_);
    return &picture;
}

C2D_Image Pictures::get(const std::string& key) {
    const Picture* picture = find(key);
    return picture && picture->texture ? C2D_Image{picture->texture.get(), &picture->part} : C2D_Image{};
}

static std::unique_ptr<C3D_Tex> makeTexture(const Pixels& pixels, Tex3DS_SubTexture& part) {
    const auto sideFor = [](int length) {
        int side = 8;
        while (side < length) side *= 2;
        return side;
    };
    const int width = sideFor(pixels.width), height = sideFor(pixels.height);
    auto texture = std::make_unique<C3D_Tex>();
    if (!C3D_TexInit(texture.get(), width, height, GPU_RGBA8)) return nullptr;
    auto* to = static_cast<u32*>(texture->data);
    std::fill(to, to + width * height, 0);
    for (int y = 0; y < pixels.height; ++y) {
        for (int x = 0; x < pixels.width; ++x) {
            // Tiles of 8 x 8, whose pixels are in Z-order
            int at = ((y >> 3) * (width >> 3) + (x >> 3)) << 6;
            for (int bit = 0; bit < 3; ++bit) at |= ((x >> bit) & 1) << (2 * bit) | ((y >> bit) & 1) << (2 * bit + 1);
            const uint8_t* from = &pixels.bytes[(static_cast<size_t>(y) * pixels.width + x) * 4];
            to[at] = static_cast<u32>(from[0]) << 24 | from[1] << 16 | from[2] << 8 | from[3];
        }
    }
    C3D_TexFlush(texture.get());
    C3D_TexSetFilter(texture.get(), GPU_LINEAR, GPU_LINEAR);
    part = {static_cast<u16>(pixels.width), static_cast<u16>(pixels.height), 0.0f, 1.0f, static_cast<float>(pixels.width) / width, 1.0f - static_cast<float>(pixels.height) / height};
    return texture;
}

void Pictures::update() {
    ++frame_;
    std::erase_if(retired_, [this](auto& entry) {
        if (frame_ - entry.first < 4) return false;
        C3D_TexDelete(entry.second.get());
        return true;
    });
    if (pictures_.empty()) return; // only this thread adds some
    LightLock_Lock(&lock_);
    size_t count = 0;
    std::unordered_map<std::string, Picture>::iterator oldest = pictures_.end();
    int made = 0;
    for (auto at = pictures_.begin(); at != pictures_.end(); ++at) {
        Picture& picture = at->second;
        if (picture.hasPixels && made < 4) { // a few in each frame, so that it does not take longer
            ++made;
            picture.texture = makeTexture(picture.pixels, picture.part);
            picture.pixels = {};
            picture.hasPixels = false;
            picture.state = picture.texture ? Picture::Ready : Picture::Missing;
        }
        if (!picture.texture) continue;
        ++count;
        if (frame_ - picture.usedAt > 60 && (oldest == pictures_.end() || picture.usedAt < oldest->second.usedAt)) oldest = at;
    }
    if (count > MOST_TEXTURES && oldest != pictures_.end()) {
        retire(oldest->second);
        pictures_.erase(oldest);
    }
    LightLock_Unlock(&lock_);
}

void Pictures::run() {
    while (!isOver_.load()) {
        // What was asked for last is on the screen now.
        std::string key, url;
        u32 generation = 0;
        LightLock_Lock(&lock_);
        Picture* next = nullptr;
        for (auto& [name, picture] : pictures_) {
            if (picture.state != Picture::Wanted || (next && picture.usedAt <= next->usedAt)) continue;
            next = &picture;
            key = name;
        }
        if (next) {
            next->state = Picture::Loading;
            generation = generation_;
            url = server_ + (key[0] == '/' ? key : "/images/" + key + ".webp");
        }
        LightLock_Unlock(&lock_);
        if (!next) {
            LightEvent_Wait(&wake_);
            continue;
        }

        const HttpResponse response = HttpClient::request("GET", url, {});
        const bool isAnswered = response.error.empty() && response.statusCode < 500;
        const auto [width, height] = sizeOf(key);
        auto pixels = response.ok() ? decodeImage(response.body, width, height) : std::nullopt;

        LightLock_Lock(&lock_);
        const auto found = generation == generation_ ? pictures_.find(key) : pictures_.end();
        if (found != pictures_.end()) {
            Picture& picture = found->second;
            if (pixels) {
                picture.pixels = std::move(*pixels);
                picture.hasPixels = true;
            } else picture.state = isAnswered ? Picture::Missing : Picture::Wanted;
        }
        LightLock_Unlock(&lock_);
        for (int i = 0; !isAnswered && i < 30 && !isOver_.load(); ++i) svcSleepThread(100 * 1000 * 1000LL);
    }
}

} // namespace gf
