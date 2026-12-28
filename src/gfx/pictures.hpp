#pragma once

#include <atomic>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <3ds.h>
#include <citro2d.h>
#include "image_decode.hpp"

namespace gf {

/**
 * Pictures of mods, which only the server has. A thread fetches those that the screens ask for, and only the latest stay
 * in memory. They are not kept on the SD card, where making one file can take seconds: a card is about 2 KB.
 */
class Pictures {
public:
    Pictures();
    ~Pictures();
    /** Whose pictures these are, without a slash at the end, or empty for a server without mods. Forgets all others. */
    void setServer(const std::string& url);
    /** An empty image while it is on its way or when there is none. Call it from the thread that draws. */
    C2D_Image get(const std::string& key);
    /** Fetches it before something needs it. */
    void prepare(const std::string& key) { find(key); }
    /** Between two frames. */
    void update();
    void shutdown();

private:
    struct Picture {
        enum State { Wanted, Loading, Ready, Missing } state = Wanted;
        u32 usedAt = 0; // frame
        Pixels pixels;  // from the thread, until they are a texture
        bool hasPixels = false;
        std::unique_ptr<C3D_Tex> texture;
        Tex3DS_SubTexture part{};
    };

    LightLock lock_{};
    LightEvent wake_{};
    Thread thread_ = nullptr;
    std::atomic<bool> isOver_{false};
    std::string server_;
    u32 generation_ = 0, frame_ = 0;
    std::unordered_map<std::string, Picture> pictures_;
    std::vector<std::pair<u32, std::unique_ptr<C3D_Tex>>> retired_; // the screens may still show them

    Picture* find(const std::string& key);
    void retire(Picture& picture);
    void run();
};

} // namespace gf
