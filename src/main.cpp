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

int main(int argc, char* argv[]) {
    const u64 startMs = osGetTime();
    romfsInit();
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
