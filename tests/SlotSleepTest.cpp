// When an idle effect may rest, and what wakes it (Source/dsp/SlotSleep.h).
#include "dsp/SlotSleep.h"
#include <cstdio>
#include <limits>

static int bad = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++bad; }

int main()
{
    constexpr double sr = 1000.0;  constexpr int n = 100;       // 0.1 s blocks
    wssleep::Sleeper s;
    auto run = [&] (double seconds, bool in, bool out, bool moved = false)      // true if it rested in the last block
    {
        bool rested = false;
        for (int i = 0; i < (int) (seconds * 10.0 + 0.5); ++i) { rested = s.skip (in, moved && i == 0, sr); if (! rested) s.ran (out, n); }
        return rested;
    };
    s.prepared();
    check (! run (1.9, true, true), "a new effect runs at first");
    check (run (0.3, true, true),   "and rests after two silent seconds");
    check (! run (0.1, false, false), "sound wakes it at once");
    check (! run (59.0, true, true), "after sound it waits a minute");
    check (run (1.2, true, true),    "then rests");
    check (! run (0.1, true, true, true), "a control wakes it");
    check (run (2.2, true, true),    "and it rests again two seconds later");
    run (0.1, false, false);
    check (! run (120.0, true, false), "a tail or hiss keeps it running");
    check (! run (59.0, true, true), "the minute starts when the tail is gone");
    check (run (1.2, true, true),    "and then it rests");
    s.prepared();
    check (! run (0.1, true, true),  "preparing starts it afresh");
    const float x[3] = { 0.0f, 5.0e-8f, -1.0e-7f }, y[2] = { 0.0f, 2.0e-7f }, z[1] = { std::numeric_limits<float>::quiet_NaN() };
    check (wssleep::silent (x, 3) && ! wssleep::silent (y, 2) && ! wssleep::silent (z, 1), "what counts as silence");
    return bad != 0;
}
