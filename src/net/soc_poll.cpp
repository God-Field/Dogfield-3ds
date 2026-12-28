#include <3ds.h>
#include <poll.h>

extern "C" {

int __real_poll(struct pollfd* fds, nfds_t count, int timeoutMs);

/**
 * Replaces poll() for the whole app, curl included (see LDFLAGS). The console handles the network calls of an app one after
 * another, so a watch that waits for the next update in there would hold up every other request for up to a second per call.
 */
int __wrap_poll(struct pollfd* fds, nfds_t count, int timeoutMs) {
    const u64 start = osGetTime();
    while (true) {
        const int ready = __real_poll(fds, count, 0);
        if (ready != 0 || (timeoutMs >= 0 && osGetTime() - start >= static_cast<u64>(timeoutMs))) return ready;
        svcSleepThread(10 * 1000 * 1000);
    }
}

}
