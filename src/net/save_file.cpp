#include "save_file.hpp"
#include <algorithm>
#include <fcntl.h>
#include <map>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>
#include "read_file.hpp"
#ifdef __3DS__
#include <3ds.h>
#endif

namespace gf {

std::atomic<int> longestSaveMs{0};

static constexpr size_t BLOCK = 4096;

static void makeParents(const std::string& path) {
    for (size_t at = path.find('/', 1); at != std::string::npos; at = path.find('/', at + 1)) {
        const std::string folder = path.substr(0, at);
        if (folder.back() != ':') mkdir(folder.c_str(), 0777);
    }
}

static void writeFile(const std::string& path, std::string text) {
    const std::string old = readFile(path);
    text.resize((std::max(old.size(), text.size()) + BLOCK - 1) / BLOCK * BLOCK, ' ');
    if (text == old) return;
    int file = open(path.c_str(), O_WRONLY);
    if (file < 0) {
        makeParents(path);
        file = open(path.c_str(), O_WRONLY | O_CREAT, 0666);
        if (file < 0) return;
    }
    for (size_t at = 0; at < text.size();) {
        const ssize_t count = write(file, text.data() + at, text.size() - at);
        if (count <= 0) break;
        at += static_cast<size_t>(count);
    }
    close(file);
}

#ifdef __3DS__
static std::mutex lock;
static std::map<std::string, std::string> waiting; // the newest text of each file
static Thread thread = nullptr;
static bool isOver = false;

static void writeWaiting(void*) {
    while (true) {
        std::string path, text;
        {
            std::lock_guard<std::mutex> guard(lock);
            if (waiting.empty()) {
                isOver = true;
                return;
            }
            path = waiting.begin()->first;
            text = std::move(waiting.begin()->second);
            waiting.erase(waiting.begin());
        }
        const u64 start = osGetTime();
        writeFile(path, std::move(text));
        longestSaveMs = std::max(longestSaveMs.load(), static_cast<int>(osGetTime() - start));
    }
}

static void joinThread() {
    if (!thread) return;
    threadJoin(thread, U64_MAX);
    threadFree(thread);
    thread = nullptr;
}

void saveFile(const std::string& path, const std::string& text) {
    std::lock_guard<std::mutex> guard(lock);
    waiting[path] = text;
    if (thread && !isOver) return; // it takes this one too
    joinThread();
    isOver = false;
    thread = threadCreate(writeWaiting, nullptr, 16 * 1024, 0x39, -1, false);
    if (thread) return;
    waiting.erase(path);
    writeFile(path, text);
}

void finishSaves() {
    joinThread();
}
#else
void saveFile(const std::string& path, const std::string& text) {
    writeFile(path, text);
}

void finishSaves() {}
#endif

} // namespace gf
