// Who has the sound, the PSP or another device, and the buttons pressed for
// the other one.
#include "ConnectView.h"
#include "RemotePresses.h"
#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
static constexpr uint64_t s = 1000000;
static ConnectState on(const char *device, bool playing = true) { ConnectState c; c.valid = true; c.activeId = device; c.playing = playing; c.durationMs = 180000; return c; }

int main() {
    {
        ConnectView view("psp");
        view.apply(on("phone"), 1 * s);
        check(view.look(1 * s).activeId == "phone", "the phone plays");
        unsigned before = view.look(1 * s).version;
        view.claim(10 * s);
        check(view.look(10 * s).activeId == "psp" && view.look(10 * s).version != before, "a song started here is here at once");
        view.apply(on("phone"), 11 * s);
        check(view.look(11 * s).activeId == "psp", "what Spotify says late does not stop it");
        view.apply(on("psp"), 12 * s);
        view.apply(on("phone"), 13 * s);
        check(view.look(13 * s).activeId == "phone", "once Spotify agreed, the phone takes over at once");
    }
    {
        // The clock was read, then a song started here before the lock was taken.
        ConnectView view("psp");
        view.apply(on("phone"), 1 * s);
        view.claim(10 * s);
        view.apply(on("phone"), 10 * s - 1);
        check(view.look(10 * s - 1).activeId == "psp", "a word dated just before the song started here does not stop it");
        view.lost(20 * s);
        check(view.look(20 * s - 1).valid, "nor is a link lost just now lost for long");
    }
    {
        ConnectView view("psp");
        view.claim(10 * s);
        view.apply(on("phone"), 14 * s);
        view.apply(on("tablet"), 15 * s);
        check(view.look(15 * s).activeId == "psp", "held for now");
        unsigned before = view.look(15 * s).version;
        check(view.look(17 * s).activeId == "tablet" && view.look(17 * s).version != before, "a device that insists gets the sound");
        view.claim(20 * s);
        view.apply(on("phone"), 21 * s);
        view.lost(22 * s);
        check(view.look(30 * s).activeId == "psp", "what a lost link said last is not kept for later");
    }
    {
        ConnectView view("psp");
        view.apply(on("phone"), 1 * s);
        view.lost(5 * s); view.lost(15 * s);
        check(view.look(24 * s).activeId == "phone", "a link that comes back soon changes nothing");
        check(!view.look(26 * s).valid, "without news the buttons are for here");
        view.apply(on("phone"), 40 * s);
        check(view.look(90 * s).activeId == "phone", "news again");
    }
    {
        ConnectView view("psp");
        view.apply(on("phone"), 0);
        unsigned before = view.look(0).version;
        view.expect("pause", -1, 4 * s);
        check(!view.look(4 * s).playing && view.look(4 * s).positionMs == 4000 && view.look(4 * s).version == before, "a pause shows at once, where the song is");
        view.expect("resume", -1, 9 * s);
        view.expect("seek_to", 90000, 10 * s);
        check(view.look(10 * s).playing && view.look(10 * s).positionMs == 90000, "a jump too");
        view.freeze(on("test")); view.claim(11 * s); view.apply(on("phone"), 12 * s);
        check(view.look(30 * s).activeId == "test", "a test state holds");
        view.thaw();
        check(!view.look(31 * s).valid, "until it is released");
    }
    RemotePresses presses; RemotePresses::Press p;
    check(presses.press("pause", -1, "phone", 0) && presses.next(p, 0) && p.action == "pause", "the first press leaves at once");
    check(!presses.press("resume", -1, "phone", 1 * s) && !presses.press("pause", -1, "phone", 1 * s), "the next ones wait for it");
    check(!presses.next(p, 2 * s), "two of them cancel out");
    check(presses.press("seek_to", 1, "phone", 3 * s) && !presses.press("seek_to", 2, "phone", 3 * s) && presses.next(p, 3 * s) && p.value == 2 && !presses.next(p, 3 * s), "the last jump wins");
    presses.press("skip_next", -1, "phone", 4 * s); presses.next(p, 4 * s);
    presses.press("seek_to", 5, "phone", 4 * s);
    for (int i = 0; i < 9; i++) presses.press("skip_next", -1, "phone", 5 * s);
    int skips = 0;
    while (presses.next(p, 6 * s)) { check(p.action == "skip_next", "a jump is for the song it was made in"); skips++; }
    check(skips == 5, "a few skips add up, not all of a tantrum");
    presses.press("pause", -1, "phone", 10 * s); presses.next(p, 10 * s);
    presses.press("skip_next", -1, "phone", 11 * s);
    check(presses.next(p, 20 * s) && p.late && p.action == "skip_next", "what waited too long comes back as late, to be undone on the screen");
    check(!presses.next(p, 20 * s) && presses.press("resume", -1, "phone", 21 * s), "and the next press works");
    check(presses.next(p, 21 * s - 1) && !p.late, "a press made just after the clock was read is not old");
    presses.lost();
    check(presses.press("pause", -1, "phone", 22 * s) && presses.next(p, 22 * s) && !presses.next(p, 22 * s), "whoever carried them out ran out of memory: the next press leaves all the same");
    check(p.to == "phone", "a press is for the device that played when it was made");
    std::puts("PASS remote: the sound is where it was started, a late word does not stop it, presses for another device do not pile up");
}
