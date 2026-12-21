#pragma once

// ThePacer: moving sound, after the machines that first made it dance. JUCE-free.
//
//   ROTATION TABLE '58  a directional loudspeaker turning on a table between microphones, here a pair to the left and right
//                       (each channel its own microphone, as each microphone had its own tape track). No pan pot at all: the level
//                       at each microphone follows the speaker's beam (COLOR = how narrow), the cone sits off the axis so its
//                       distance to each microphone changes (CHARACTER = Doppler, up to 0.4 m off axis), and each microphone hears
//                       the speaker darker as it turns away.
//   SPACE DESK '51      a hand in the air: the position heads for a new place every cycle, carried by the inertia of an arm
//                       (CHARACTER = how heavy), with a little tremor (COLOR). Moves front / back as well as left / right.
//   QUAD JOYSTICK '67   a joystick driving four speakers, folded to stereo: circle, figure 8, square or swing paths. Sound behind
//                       the listener is a little quieter and darker (COLOR = how much).
//   PEDAL PAN '76       a 1970s pedal: a ramp wave on the left output and a triangle on the right, with a 4-stage phaser in front
//                       (COLOR = phaser feedback, CHARACTER = phaser amount).
//   OPTO PAN            the LFO lights a lamp facing two photocells: a lamp is quick to light and slow to die, a photocell is slow to
//                       let go, so the pan leans and lurches. COLOR = lamp (fast LED .. lazy bulb), CHARACTER = photocell memory.
//   VCA PAN '72         the modular way: an LFO and an inverted copy into two VCAs. Shapes: sine, triangle, square, saw up, saw
//                       down, sample & hold, smooth random. COLOR = slew.
//   TRIGGER PAN '81     triggered rack panning: each time the input crosses THRESHOLD counts a hit; after COUNTER hits (1-8) the
//                       sound sweeps to the other side and stays (CLAMP), or, with clamp off, an LFO pans and the input level pushes
//                       it. CHARACTER = sweep time (0.25 .. 20 s), COLOR = how much the input level pushes, SYMMETRY = left-to-right
//                       against right-to-left speed.
// Shared: SPEED or tempo SYNC, DEPTH, OFFSET, SYMMETRY (rise against fall of the cycle), DANCE (louder playing moves faster),
// RETRIGGER (each hit restarts the cycle), pan law, input (mono sum, stereo balance, or stereo rotate), MIX and OUTPUT.
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace pacer
{
    constexpr double kPi = 3.141592653589793;
    constexpr double kTwoPi = 2.0 * kPi;

    enum Machine { rotation = 0, spaceDesk, joystick, pedal, opto, vca, trigger, kNumMachines };
    enum Input { monoSum = 0, balance, rotate };

    // tempo sync: beats per cycle
    constexpr double kDivisions[12] = { 16, 8, 4, 2, 1, 0.5, 0.25, 0.125, 1.5, 0.75, 2.0 / 3.0, 1.0 / 3.0 };
    constexpr const char* kDivisionNames[12] = { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4 dotted", "1/8 dotted", "1/4 triplet", "1/8 triplet" };

    struct Settings
    {
        int machine = vca;
        double speedHz = 1.0;            // 0.02 .. 20
        bool sync = false;
        int division = 4;
        double depth = 1.0;              // 0 .. 1
        int shape = 0;                   // the machine's shape / pattern
        double color = 0.5, character = 0.5;
        double symmetry = 0.0;           // -1 .. 1
        double offset = 0.0;             // -1 .. 1
        double dance = 0.0;              // 0 .. 1
        bool retrigger = false;
        int panLaw = 0;                  // 0: -3 dB, 1: -4.5 dB, 2: -6 dB
        int input = monoSum;
        double thresholdDb = -30.0;
        int counter = 1;                 // 1 .. 8
        bool clamp = true;
        bool reverse = false;            // direction: counter-clockwise / right-to-left start
        double mix = 1.0, outputDb = 0.0;
    };

    // where the sound is, for the display
    struct Telemetry
    {
        std::atomic<float> x { 0.0f }, z { 0.0f }, angle { 0.0f }, hit { 0.0f };
    };

    struct OnePole
    {
        double a = 0, z = 0;
        void set (double fs, double hz) { a = std::exp (-kTwoPi * std::min (hz, fs * 0.45) / fs); }
        double process (double x) { z = x + a * (z - x); return z; }
    };

    class Pacer
    {
    public:
        void prepare (double sampleRate)
        {
            fs = sampleRate;
            int n = 1; while (n < (int) (0.02 * fs) + 8) n <<= 1;     // 20 ms: the rotation table's sound paths
            line.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
            reset();
            update();
        }

        void reset()
        {
            std::fill (line.begin(), line.end(), 0.0f);
            phase = 0; phase2 = 0; env = 0; armed = true; count = 0; side = -1; pos = -1; posT = 0;
            hand = handV = handZ = handZV = 0; handTarget = handTargetZ = 0;
            lampA = lampB = cellA = cellB = 0; slewed = 0; rndA = rndB = 0; held = 0; held2 = 0; prevHeldStep = 0;
            for (auto& f : micLp) f.z = 0;
            for (auto& a : ap) a = 0;
            phFb = 0; rearL.z = rearR.z = 0;
        }

        void setSettings (const Settings& n)
        {
            const bool redo = n.machine != s.machine || n.color != s.color;
            if (n.machine != s.machine) { phase = 0; pos = n.reverse ? 1 : -1; side = n.reverse ? 1 : -1; count = 0; }
            s = n;
            if (redo) update();
        }

        // host tempo: when the transport runs and Sync is on, the cycle locks to the beat
        void setTempo (double bpm, double ppq, bool playing) { hostBpm = bpm > 0 ? bpm : 120.0; hostPpq = ppq; hostPlaying = playing; }

        Telemetry telemetry;

        void process (float* L, float* R, int n)
        {
            const double rate = s.sync ? hostBpm / 60.0 / kDivisions[std::clamp (s.division, 0, 11)] : std::clamp (s.speedHz, 0.005, 40.0);
            if (s.sync && hostPlaying)
                phase = std::fmod (hostPpq / kDivisions[std::clamp (s.division, 0, 11)], 1.0);
            const double thr = std::pow (10.0, s.thresholdDb / 20.0);
            const double out = std::pow (10.0, s.outputDb / 20.0), mix = std::clamp (s.mix, 0.0, 1.0);
            const double aEnvA = 1.0 - std::exp (-1.0 / (0.001 * fs)), aEnvR = 1.0 - std::exp (-1.0 / (0.12 * fs));
            float hitShown = telemetry.hit.load();

            for (int i = 0; i < n; ++i)
            {
                const double dl = L[i], dr = R[i], mono = 0.5 * (dl + dr);
                const double a = std::abs (mono);
                env += (a - env) * (a > env ? aEnvA : aEnvR);

                // a hit: the level crosses the threshold, and must fall back below it before the next one counts
                bool hit = false;
                if (armed && env > thr) { hit = true; armed = false; }
                else if (! armed && env < thr * 0.6) armed = true;
                if (hit) hitShown = 1.0f;

                const double envNorm = std::clamp (env / 0.3, 0.0, 1.0);
                const double r = rate * (1.0 + 3.0 * std::clamp (s.dance, 0.0, 1.0) * envNorm);
                if (s.retrigger && hit && s.machine != trigger) phase = 0;
                const double prev = phase;
                dph = r / fs;
                phase += dph;
                const bool wrapped = phase >= 1.0;
                phase -= std::floor (phase);
                (void) prev;

                double wl = 0, wr = 0;
                switch (s.machine)
                {
                    case rotation: rotationTable (mono, wl, wr); break;
                    case pedal:    pedalPan (mono, wl, wr); break;
                    case opto:     optoPan (mono, dl, dr, wl, wr); break;
                    default:
                    {
                        double x = 0, z = 0;
                        if (s.machine == spaceDesk) spaceDeskPos (wrapped, x, z);
                        else if (s.machine == joystick) joystickPos (x, z);
                        else if (s.machine == vca) x = vcaPos (wrapped);
                        else x = triggerPos (hit, envNorm);
                        x = std::clamp (x * (s.machine == trigger ? 1.0 : s.depth) + s.offset, -1.0, 1.0);
                        place (x, z, mono, dl, dr, wl, wr);
                        telemetry.x.store ((float) x);
                        telemetry.z.store ((float) z);
                        break;
                    }
                }
                L[i] = (float) ((mix * wl + (1.0 - mix) * dl) * out);
                R[i] = (float) ((mix * wr + (1.0 - mix) * dr) * out);
            }
            telemetry.hit.store (hitShown * std::pow (0.5f, (float) n / (float) (0.05 * fs)));
        }

        // centre-unity gains for a position -1 .. 1 under the chosen pan law (the hard side is +3, +4.5 or +6 dB)
        static void gains (double x, int law, double& gl, double& gr)
        {
            static const double k[3] = { 1.0, 1.5, 2.0 };
            const double kk = k[std::clamp (law, 0, 2)], th = (std::clamp (x, -1.0, 1.0) + 1.0) * kPi * 0.25;
            const double norm = std::pow (std::cos (kPi * 0.25), kk);
            gl = std::pow (std::cos (th), kk) / norm;
            gr = std::pow (std::sin (th), kk) / norm;
        }

    private:
        double warp (double ph) const     // SYMMETRY: the first half of the cycle takes longer or shorter than the second
        {
            const double sy = 0.5 + 0.45 * std::clamp (s.symmetry, -1.0, 1.0);
            return ph < sy ? 0.5 * ph / sy : 0.5 + 0.5 * (ph - sy) / (1.0 - sy);
        }
        // PolyBLEP residual of a unit step (t = phase since the step, dt = phase per sample): puts a hard LFO edge
        // between samples instead of on the sample grid, so a square / saw / sample & hold pan does not alias.
        static double polyBlep (double t, double dt)
        {
            if (dt <= 0.0) return 0.0;
            dt = std::min (dt, 0.5);
            t -= std::floor (t);
            if (t < dt)       { const double x = t / dt;         return x + x - x * x - 1.0; }
            if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return x * x + x + x + 1.0; }
            return 0.0;
        }
        // phase per sample after the SYMMETRY warp, at warped phase w
        double warpedDt (double w) const
        {
            const double sy = 0.5 + 0.45 * std::clamp (s.symmetry, -1.0, 1.0);
            return dph * (w - std::floor (w) < 0.5 ? 0.5 / sy : 0.5 / (1.0 - sy));
        }
        // shapeOf with its jumps band-limited
        double shapeOfBl (int shape, double ph, bool wrapped)
        {
            double v = shapeOf (shape, ph, wrapped);
            const double dt = warpedDt (ph);
            switch (shape)
            {
                case 2: v += polyBlep (ph, dt) - polyBlep (ph + 0.5, dt); break;
                case 3: v -= polyBlep (ph, dt); break;
                case 4: v += polyBlep (ph, dt); break;
                case 5: v += 0.5 * (ph < 0.5 ? prevHeldStep : held2 - held) * polyBlep (ph, dt); break;
                default: break;
            }
            return v;
        }
        double rand01() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; }

        // place a position (x left/right, z front/back: > 0 is behind) using the input mode and the rear cue
        void place (double x, double z, double mono, double dl, double dr, double& wl, double& wr)
        {
            double gl, gr;
            if (s.input == balance)
            {
                gains (x, s.panLaw, gl, gr);
                wl = dl * gl; wr = dr * gr;
            }
            else if (s.input == rotate)
            {
                double l1, r1, l2, r2;
                gains (std::clamp (x - 0.5, -1.0, 1.0), s.panLaw, l1, r1);
                gains (std::clamp (x + 0.5, -1.0, 1.0), s.panLaw, l2, r2);
                wl = 0.7071 * (dl * l1 + dr * l2); wr = 0.7071 * (dl * r1 + dr * r2);
            }
            else
            {
                gains (x, s.panLaw, gl, gr);
                wl = mono * gl; wr = mono * gr;
            }
            const double behind = std::max (0.0, z) * (s.machine == joystick ? std::clamp (s.color, 0.0, 1.0) : 0.6);
            if (behind > 0.001)
            {
                const double dark = 0.75 * behind;
                wl = (wl * (1.0 - dark) + rearL.process (wl) * dark) * (1.0 - 0.3 * behind);
                wr = (wr * (1.0 - dark) + rearR.process (wr) * dark) * (1.0 - 0.3 * behind);
            }
            else { rearL.process (wl); rearR.process (wr); }
        }

        void update()
        {
            rearL.set (fs, 2500.0); rearR.set (fs, 2500.0);
            // the rotation table's beam: normalise so the average level stays where it was
            beam = 0.5 + 2.5 * std::clamp (s.color, 0.0, 1.0);
            double avg = 0;
            for (int k = 0; k < 64; ++k) avg += std::pow (0.5 + 0.5 * std::cos (kTwoPi * k / 64.0), beam);
            avg /= 64.0;
            rotNorm = 1.0 / (1.41 * avg);
        }

        //==========================================================================
        void rotationTable (double x, double& wl, double& wr)
        {
            line[(size_t) w] = (float) x; w = (w + 1) & mask;
            const double ph = s.reverse ? -phase : phase;
            const double phi = kTwoPi * ph;
            const double rho = 0.4 * std::clamp (s.character, 0.0, 1.0), R = 1.5;    // metres: cone off the axis, microphones away
            static const double micAngle[2] = { kPi * 0.5, -kPi * 0.5 };                 // left, right
            double m[2];
            for (int k = 0; k < 2; ++k)
            {
                const double rel = phi - micAngle[k];
                const double d = std::sqrt (R * R + rho * rho - 2.0 * R * rho * std::cos (rel));
                const double delay = (d - (R - rho)) / 343.0 * fs + 2.0;                // relative to the nearest the cone gets
                const double dir = std::pow (0.5 + 0.5 * std::cos (rel), beam);
                micLp[k].set (fs, 900.0 + 15000.0 * std::pow (dir, 0.7));           // darker as the speaker turns away
                m[k] = micLp[k].process (tapf (delay) * dir);
            }
            const double sl = m[0] * rotNorm, sr = m[1] * rotNorm;
            const double depth = std::clamp (s.depth, 0.0, 1.0);
            const double still = tapf (2.0);
            wl = depth * sl + (1.0 - depth) * still;
            wr = depth * sr + (1.0 - depth) * still;
            telemetry.angle.store ((float) phi);
            telemetry.x.store ((float) -std::sin (phi));
            telemetry.z.store ((float) -std::cos (phi));
        }

        double tapf (double d) const
        {
            d = std::clamp (d, 1.0, (double) mask - 3.0);
            const int i = (int) d; const double f = d - i;
            const double a = line[(size_t) ((w - 1 - i) & mask)], b = line[(size_t) ((w - 2 - i) & mask)];
            return a + (b - a) * f;
        }

        void spaceDeskPos (bool wrapped, double& x, double& z)
        {
            if (wrapped)
            {
                handTarget = (2.0 * rand01() - 1.0);
                handTargetZ = (2.0 * rand01() - 1.0) * 0.8;
            }
            const double tau = 0.03 + 0.6 * std::clamp (s.character, 0.0, 1.0), om = 1.0 / tau, dt = 1.0 / fs;
            handV += ((handTarget - hand) * om * om - 2.0 * om * handV) * dt;   hand += handV * dt;
            handZV += ((handTargetZ - handZ) * om * om - 2.0 * om * handZV) * dt; handZ += handZV * dt;
            phase2 += 7.3 / fs; phase2 -= std::floor (phase2);
            const double tremor = 0.04 * std::clamp (s.color, 0.0, 1.0) * (std::sin (kTwoPi * phase2) + 0.5 * std::sin (kTwoPi * phase2 * 2.37));
            x = hand + tremor;
            z = handZ;
        }

        void joystickPos (double& x, double& z)
        {
            double ph = warp (phase);
            if (s.reverse) ph = 1.0 - ph;
            const double a = kTwoPi * ph;
            double px = std::sin (a), py = std::cos (a);
            switch (std::clamp (s.shape, 0, 3))
            {
                case 1: py = std::sin (2.0 * a); break;                                                   // figure 8
                case 2: px = std::clamp (1.5 * px, -1.0, 1.0); py = std::clamp (1.5 * py, -1.0, 1.0); break;  // square
                case 3: py = 0.3 * px; break;                                                             // swing
                default: break;                                                                          // circle
            }
            x = px; z = -py * std::clamp (s.depth, 0.0, 1.0);
        }

        double shapeOf (int shape, double ph, bool wrapped)
        {
            switch (shape)
            {
                case 1: return 4.0 * std::abs (ph - 0.5) - 1.0;                       // triangle
                case 2: return ph < 0.5 ? 1.0 : -1.0;                                 // square
                case 3: return 2.0 * ph - 1.0;                                        // saw up
                case 4: return 1.0 - 2.0 * ph;                                        // saw down
                case 5: if (wrapped) { prevHeldStep = held2 - held; held = held2; held2 = 2.0 * rand01() - 1.0; } return held;   // sample & hold (next value drawn a cycle early so its edge can be band-limited)
                case 6:                                                                // smooth random
                    if (wrapped) { rndA = rndB; rndB = 2.0 * rand01() - 1.0; }
                    return rndA + (rndB - rndA) * (0.5 - 0.5 * std::cos (kPi * ph));
                default: return std::sin (kTwoPi * ph);                               // sine
            }
        }

        double vcaPos (bool wrapped)
        {
            double v = shapeOfBl (std::clamp (s.shape, 0, 6), warp (phase), wrapped);
            if (s.reverse) v = -v;
            const double slew = std::pow (std::clamp (s.color, 0.0, 1.0), 2.0) * 0.25;   // seconds
            const double a = slew <= 0.0005 ? 1.0 : 1.0 - std::exp (-1.0 / (slew * fs));
            slewed += (v - slewed) * a;
            return slewed;
        }

        void pedalPan (double x, double& wl, double& wr)
        {
            // 4-stage phaser in front, its own slow sweep
            phase2 += 0.35 / fs; phase2 -= std::floor (phase2);
            const double f = 250.0 * std::pow (8.0, 0.5 + 0.5 * std::sin (kTwoPi * phase2));
            const double t = std::tan (kPi * std::min (f, fs * 0.45) / fs), c = (t - 1.0) / (t + 1.0);
            double y = x + std::clamp (s.color, 0.0, 1.0) * 0.85 * phFb;
            for (auto& st : ap) { const double o = c * y + st; st = y - c * o; y = o; }
            phFb = y;
            const double amt = std::clamp (s.character, 0.0, 1.0);
            const double sig = x * (1.0 - 0.5 * amt) + y * 0.5 * amt * 2.0 * 0.5;
            // a ramp on the left, a triangle on the right
            const double ph = s.reverse ? 1.0 - phase : phase;
            const double ramp = ph + (s.reverse ? 0.5 : -0.5) * polyBlep (s.reverse ? -ph : ph, dph), tri = 1.0 - std::abs (2.0 * ph - 1.0) * 1.0;
            const double d = std::clamp (s.depth, 0.0, 1.0);
            const double gl = 1.0 - d * (1.0 - ramp), gr = 1.0 - d * tri;
            wl = sig * gl * 1.25;
            wr = sig * gr * 1.25;
            telemetry.x.store ((float) std::clamp ((gr - gl) / std::max (0.2, gl + gr), -1.0, 1.0));
            telemetry.z.store (0.0f);
        }

        void optoPan (double x, double dl, double dr, double& wl, double& wr)
        {
            int sh = std::clamp (s.shape, 0, 2);
            double v = shapeOf (sh, warp (phase), false);
            if (s.reverse) v = -v;
            const double drive = 0.5 + 0.5 * v;                                      // lamp A; lamp B gets the rest
            const double col = std::clamp (s.color, 0.0, 1.0), mem = std::clamp (s.character, 0.0, 1.0);
            const double rise = 0.002 + 0.06 * col, fall = rise * (3.0 + 6.0 * col);  // a bulb is slow to light and slower to die
            auto follow = [this] (double& st, double target, double up, double down)
            { st += (target - st) * (1.0 - std::exp (-1.0 / ((target > st ? up : down) * fs))); };
            follow (lampA, drive, rise, fall);
            follow (lampB, 1.0 - drive, rise, fall);
            const double cellFall = 0.03 + 0.5 * mem;                                 // photocells let go slowly
            follow (cellA, std::pow (lampA, 1.4), 0.004, cellFall);
            follow (cellB, std::pow (lampB, 1.4), 0.004, cellFall);
            auto g = [] (double c) { return c * 1.25 / (c + 0.25); };
            const double d = std::clamp (s.depth, 0.0, 1.0);
            const double gl = (1.0 - d) + d * g (cellA) * 1.4, gr = (1.0 - d) + d * g (cellB) * 1.4;
            if (s.input == balance) { wl = dl * gl; wr = dr * gr; }
            else { wl = x * gl; wr = x * gr; }
            telemetry.x.store ((float) std::clamp ((gr - gl) / std::max (0.2, gl + gr) * 1.6 + s.offset, -1.0, 1.0));
            telemetry.z.store (0.0f);
        }

        double triggerPos (bool hit, double envNorm)
        {
            const double col = std::clamp (s.color, 0.0, 1.0);
            const double sweep = 0.25 + 19.75 * std::pow (std::clamp (s.character, 0.0, 1.0), 2.0);   // seconds for a full pan
            if (s.clamp)
            {
                if (hit && ++count >= std::clamp (s.counter, 1, 8)) { count = 0; side = -side; }
                const double target = side * std::clamp (s.depth, 0.0, 1.0);
                const double sym = std::clamp (s.symmetry, -1.0, 1.0) * 0.8;
                const double t = sweep * (target > pos ? 1.0 + sym : 1.0 - sym);
                const double step = 2.0 / (std::max (0.05, t) * fs);
                pos += std::clamp (target - pos, -step, step);
                return pos + col * envNorm * 0.5 * -side;
            }
            // clamp off: an LFO pans, the control voltage is damped, and the input level pushes it
            const double v = std::sin (kTwoPi * warp (phase)) * std::clamp (s.depth, 0.0, 1.0) * (s.reverse ? -1.0 : 1.0) + col * (envNorm - 0.3);
            const double a = 1.0 - std::exp (-1.0 / (0.25 * sweep * fs / 4.0));
            posT += (v - posT) * a;
            return posT;
        }

        //==========================================================================
        double fs = 48000.0;
        Settings s;
        double hostBpm = 120.0, hostPpq = 0.0;
        bool hostPlaying = false;

        double phase = 0, phase2 = 0, env = 0;
        bool armed = true;
        int count = 0;
        double side = -1, pos = -1, posT = 0;
        double hand = 0, handV = 0, handZ = 0, handZV = 0, handTarget = 0, handTargetZ = 0;
        double lampA = 0, lampB = 0, cellA = 0, cellB = 0;
        double slewed = 0, rndA = 0, rndB = 0, held = 0, held2 = 0, prevHeldStep = 0, dph = 0;
        uint32_t seed = 2024u;

        std::vector<float> line;
        int mask = 0, w = 0;
        std::array<OnePole, 4> micLp;
        double beam = 1.0, rotNorm = 1.0;
        std::array<double, 4> ap {};
        double phFb = 0;
        OnePole rearL, rearR;
    };
}
