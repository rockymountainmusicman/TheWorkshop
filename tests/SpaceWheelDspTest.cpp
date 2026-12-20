// JUCE-free tests of SpaceWheel's motion program and IR shaping.
#include "WheelDsp.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static wheel::Settings allOn()
{
    wheel::Settings s;
    s.active.fill (true);
    return s;
}

int main()
{
    using namespace wheel;
    Program p;

    // 1. rotate: 1 2 3 4 5 1 ..., holds and then fades
    {
        auto s = allOn(); s.glide = 0.5;
        for (int k = 0; k < 12; ++k)
        {
            const auto b = p.blendAt (s, k + 0.25);
            CHECK (b.from == k % 5 && b.to == (k + 1) % 5 && b.x == 0.0);
        }
        CHECK (std::abs (p.blendAt (s, 0.75).x - 0.5) < 1e-9);
    }
    // 2. equal power keeps the power constant through a fade
    {
        for (double x = 0; x <= 1.0; x += 0.05)
        {
            double a, b; crossfade (Curve::equalPower, x, a, b);
            CHECK (std::abs (a * a + b * b - 1.0) < 1e-9);
            crossfade (Curve::linear, x, a, b);
            CHECK (std::abs (a + b - 1.0) < 1e-9);
            crossfade (Curve::sCurve, x, a, b);
            CHECK (std::abs (a * a + b * b - 1.0) < 1e-9);
            crossfade (Curve::exponential, x, a, b);
            CHECK (a >= 0 && a <= 1 && b >= 0 && b <= 1);
        }
    }
    // 3. ping-pong over three active slots (1, 3, 5): 0 2 4 2 0 2 4
    {
        auto s = allOn(); s.active = { true, false, true, false, true }; s.mode = Mode::pingPong;
        const int want[] = { 0, 2, 4, 2, 0, 2, 4, 2 };
        for (int k = 0; k < 8; ++k) CHECK (p.blendAt (s, k + 0.1).from == want[k]);
    }
    // 4. random never repeats a slot on consecutive steps and uses every slot
    {
        auto s = allOn(); s.mode = Mode::random; p.reset();
        int last = -1, seen[5] = {};
        for (int k = 0; k < 400; ++k)
        {
            const auto b = p.blendAt (s, k + 0.1);
            CHECK (b.from != last); CHECK (b.from != b.to);
            last = b.from; seen[b.from]++;
        }
        for (int c = 0; c < 5; ++c) CHECK (seen[c] > 40);
        // the next step it fades to is the one that then plays
        for (int k = 0; k < 50; ++k)
        {
            const int to = p.blendAt (s, k + 0.9).to;
            CHECK (to == p.blendAt (s, k + 1.1).from);
        }
        // asked out of order (the right channel runs ahead of the left, or the compiler evaluates the right side first)
        p.reset();
        for (int k = 0; k < 50; ++k)
        {
            const int later = p.blendAt (s, k + 1.5).from;      // ask ahead first
            const int now = p.blendAt (s, k + 0.5).to;          // then the step before it
            CHECK (later == now);
        }
    }
    // 5. sequence with step lengths and skipped (inactive) slots
    {
        auto s = allOn(); s.mode = Mode::sequence; s.numSteps = 4;
        s.steps[0] = { 4, 4, 0.0 };    // slot 5, 2 units
        s.steps[1] = { 0, 2, 0.0 };    // slot 1, 1 unit
        s.steps[2] = { 1, 1, 0.0 };    // slot 2, half a unit (switched off below)
        s.steps[3] = { 2, 0, 0.5 };    // slot 3, a quarter
        s.active[1] = false;
        CHECK (p.blendAt (s, 0.5).from == 4);
        CHECK (p.blendAt (s, 1.9).from == 4);
        CHECK (p.blendAt (s, 2.5).from == 0);
        CHECK (p.blendAt (s, 3.05).from == 2);
        CHECK (p.blendAt (s, 3.2).to == 4 && p.blendAt (s, 3.2).x > 0.5);
        CHECK (p.blendAt (s, 3.25 + 0.5).from == 4);   // the cycle (3.25 units) starts again
    }
    // 6. manual morph goes once round the wheel and spread puts the right side ahead
    {
        auto s = allOn(); s.mode = Mode::manual;
        s.morph = 0.0; CHECK (p.blendAt (s, 0).from == 0 && p.blendAt (s, 0).x == 0.0);
        s.morph = 0.5; CHECK (p.blendAt (s, 0).from == 2 && std::abs (p.blendAt (s, 0).x - 0.5) < 1e-9);
        s.morph = 0.9; CHECK (p.blendAt (s, 0).from == 4 && p.blendAt (s, 0).to == 0);
        s.morph = 0.0; s.spread = 1.0;
        Gains l, r; p.gains (s, 0, l, r);
        CHECK (l[0] > 0.99f && r[1] > 0.99f);
    }
    // 7. spread in rotate: right is one step ahead
    {
        auto s = allOn(); s.glide = 0.0; s.spread = 1.0;
        Gains l, r; p.gains (s, 2.5, l, r);
        CHECK (l[2] == 1.0f && r[3] == 1.0f);
    }
    // 8. one or no active slot
    {
        auto s = allOn(); s.active = { false, false, true, false, false };
        auto g = p.gainsAt (s, 7.3); CHECK (g[2] == 1.0f && g[0] == 0.0f);
        s.active.fill (false); g = p.gainsAt (s, 1.0);
        for (float v : g) CHECK (v == 0.0f);
    }
    // 9. shaping: length, start and size
    {
        std::vector<std::vector<float>> ir (2, std::vector<float> (48000, 0.5f));
        Shape sh; sh.lengthMs = 100;
        CHECK (shapeIr (ir, 48000, sh)[0].size() == 4800);
        sh = {}; sh.startMs = 500;
        CHECK (shapeIr (ir, 48000, sh)[1].size() == 24000);
        sh = {}; sh.sizePercent = 200;
        CHECK (shapeIr (ir, 48000, sh)[0].size() == 96000);
    }
    std::printf (fails ? "%d FAILED\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
