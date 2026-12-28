#include <cstdio>
#include <malloc.h>
#include <3ds.h>
#include "audio/audio_manager.hpp"
#include "gfx/assets.hpp"
#include "gfx/stereo_renderer.hpp"
#include "net/http_client.hpp"
#include "net/save_file.hpp"
#include "ui/app.hpp"

static bool hasSlept = false;
static void onApt(APT_HookType hook, void*) {
    if (hook == APTHOOK_ONWAKEUP || hook == APTHOOK_ONRESTORE) hasSlept = true;
}

#ifdef GODFIELD_SMALL
/** A test build without pictures and sounds, which is quick to send, takes them from a whole app sent before. */
static bool mountFrom(const char* path) {
    Handle file = 0;
    if (R_FAILED(FSUSER_OpenFileDirectly(&file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0))) return false;
    u32 header[11] = {}, count = 0; // the last one tells where the files start
    if (R_SUCCEEDED(FSFILE_Read(file, &count, 0, header, sizeof(header))) && count == sizeof(header) && header[0] == 0x58534433 && header[10]
        && R_SUCCEEDED(romfsMountFromFile(file, header[10], "romfs"))) return true;
    FSFILE_Close(file);
    return false;
}

static bool mountFiles() {
    if (mountFrom("/3ds/godfield-3ds.3dsx") || mountFrom("/3ds/godfield-3ds/godfield-3ds.3dsx")) return true;
    gfxInitDefault();
    consoleInit(GFX_TOP, nullptr);
    printf("No godfield-3ds.3dsx in /3ds to take the pictures from.\nPress START.\n");
    while (aptMainLoop() && !(hidScanInput(), hidKeysDown() & KEY_START)) gspWaitForVBlank();
    gfxExit();
    return false;
}
#else
static bool mountFiles() {
    romfsInit();
    return true;
}
#endif

int main(int argc, char* argv[]) {
    const u64 startMs = osGetTime();
    if (!mountFiles()) return 0;
    cfguInit();

    // 1 MB aligned buffer for soc:U networking
    u32* socBuffer = static_cast<u32*>(memalign(0x1000, 0x100000));
    if (socBuffer) {
        socInit(socBuffer, 0x100000);
    }

    gf::HttpClient::initGlobal();

    gf::StereoRenderer gfx;
    gfx.init();

    gf::Assets assets;
    assets.init();

    gf::AudioManager audio;
    audio.init();

    {
        gf::App app(audio, assets, gfx);
        app.init(argc > 1 ? argv[1] : nullptr, startMs);

        aptHookCookie aptCookie;
        aptHook(&aptCookie, onApt, nullptr);
        u64 lastTick = osGetTime();
        while (aptMainLoop() && !app.shouldQuit()) {
            u64 now = osGetTime();
            float dtMs = static_cast<float>(now - lastTick);
            lastTick = now;
            if (dtMs > 100.0f) dtMs = 100.0f;
            if (dtMs < 0.0f) dtMs = 16.667f;

            if (hasSlept) app.reconnect();
            hasSlept = false;
            app.update(dtMs);
            app.render();
        }
        aptUnhook(&aptCookie);
    }

    gf::finishSaves();
    audio.shutdown();
    assets.shutdown();
    gfx.shutdown();
    gf::HttpClient::cleanupGlobal();
    if (socBuffer) {
        socExit();
        free(socBuffer);
    }
    cfguExit();
    romfsExit();
    return 0;
}
