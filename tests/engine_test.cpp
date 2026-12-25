// Offline checks for the DSP engine: g++ -O2 -std=c++17 -I../Source engine_test.cpp
#include "Engine.h"
#include <cstdio>
#include <random>

using dmr::Engine;

static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK  " : "FAIL", what); if (! ok) ++fails; }

static void run (Engine& e, std::vector<float>& l, std::vector<float>& r)
{
    for (size_t i = 0; i < l.size(); i += 512)
    {
        const int n = (int) std::min<size_t> (512, l.size() - i);
        e.process (l.data() + i, r.data() + i, n);
    }
}

static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (b - a));
}

int main()
{
    const double sr = 48000; const size_t n = 4 * 48000;
    std::mt19937 rng (1); std::normal_distribution<float> nd (0, 0.3f);
    std::vector<float> L0 (n), R0 (n);
    for (size_t i = 0; i < n; ++i) { float a = nd (rng), b = nd (rng); L0[i] = a + 0.5f * b; R0[i] = a - 0.7f * b; }

    for (int mode = 0; mode < 2; ++mode)
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = mode; e.setParams (p);
        auto l = L0, r = R0; run (e, l, r);
        const int D = e.latency(); bool exact = true;
        for (size_t i = (size_t) D; i < n; ++i)
            if (l[i] != L0[i - (size_t) D] || r[i] != R0[i - (size_t) D]) { exact = false; break; }
        check (exact, mode ? "Linear phase: neutral output is bit-identical (delayed by latency)"
                           : "Zero latency: neutral output is bit-identical");
    }

    // anti-phase source: L = x, R = -x -> mono is silent. Width 0 + Recover 100 % must restore it.
    for (int mode = 0; mode < 2; ++mode)
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = mode;
        for (int b = 0; b < 3; ++b) { p.width[b] = 0; p.recover[b] = 1; }
        e.setParams (p);
        std::vector<float> l (n), r (n);
        for (size_t i = 0; i < n; ++i) { l[i] = nd (rng); r[i] = -l[i]; }
        auto x = l; run (e, l, r);
        std::vector<float> mono (n); for (size_t i = 0; i < n; ++i) mono[i] = 0.5f * (l[i] + r[i]);
        const double ratio = rms (mono, n / 2, n) / rms (x, n / 2, n);
        std::printf ("      anti-phase mono level after recovery: %.2f dB\n", 20 * std::log10 (ratio));
        check (ratio > 0.9 && ratio < 1.1, mode ? "Linear phase: anti-phase content recovered in mono"
                                                : "Zero latency: anti-phase content recovered in mono");
    }

    // hard-panned source must NOT gain level when narrowed with recovery
    {
        Engine e; e.prepare (sr); Engine::Params p;
        for (int b = 0; b < 3; ++b) { p.width[b] = 0; p.recover[b] = 1; }
        e.setParams (p);
        std::vector<float> l (n), r (n, 0.0f);
        for (size_t i = 0; i < n; ++i) l[i] = nd (rng);
        auto x = l; run (e, l, r);
        const double ratio = rms (l, n / 2, n) / (0.5 * rms (x, n / 2, n));
        std::printf ("      hard-panned, narrowed: %.2f dB vs plain mono\n", 20 * std::log10 (ratio));
        check (std::abs (20 * std::log10 (ratio)) < 0.5, "Panned source: no level jump when narrowed");
    }

    // phantom centre: +6 dB on a pure centre source, nothing on a hard-panned one
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = 1;
        for (int b = 0; b < 3; ++b) p.phantomDb[b] = 6;
        e.setParams (p);
        std::vector<float> l (n), r (n);
        for (size_t i = 0; i < n; ++i) { l[i] = nd (rng); r[i] = l[i]; }
        auto x = l; run (e, l, r);
        const int D = e.latency();
        const double g = rms (l, n / 2, n) / rms (x, n / 2 - (size_t) D, n - (size_t) D);
        std::printf ("      phantom +6 dB on centre source: %+.2f dB\n", 20 * std::log10 (g));
        check (std::abs (20 * std::log10 (g) - 6) < 0.3, "Phantom centre: centre source follows the gain (transient protect on)");

        Engine e2; e2.prepare (sr); e2.setParams (p);
        for (size_t i = 0; i < n; ++i) { l[i] = nd (rng); r[i] = 0; }
        x = l; run (e2, l, r);
        const double g2 = rms (l, n / 2, n) / rms (x, n / 2 - (size_t) D, n - (size_t) D);
        std::printf ("      phantom +6 dB on hard-left source: %+.3f dB\n", 20 * std::log10 (g2));
        check (std::abs (20 * std::log10 (g2)) < 0.05, "Phantom centre: side source untouched");
    }

    // Recover 200 % at full width: anti-phase content becomes audible in mono
    {
        Engine e; e.prepare (sr); Engine::Params p;
        for (int b = 0; b < 3; ++b) p.recover[b] = 2;
        e.setParams (p);
        std::vector<float> l (n), r (n);
        for (size_t i = 0; i < n; ++i) { l[i] = nd (rng); r[i] = -l[i]; }
        auto x = l; run (e, l, r);
        std::vector<float> mono (n); for (size_t i = 0; i < n; ++i) mono[i] = 0.5f * (l[i] + r[i]);
        const double ratio = rms (mono, n / 2, n) / rms (x, n / 2, n);
        std::printf ("      Recover 200 %%, Width 100 %%: anti-phase mono level %.2f dB\n", 20 * std::log10 (ratio));
        check (ratio > 0.9 && ratio < 1.1, "Recover > 100 %: mono reinforcement at full width");
    }

    // Gain match: Width 160 % + Recover 200 % (much louder) keeps the overall level
    {
        Engine e; e.prepare (sr); Engine::Params p; p.gainMatch = true;
        for (int b = 0; b < 3; ++b) { p.width[b] = 1.6; p.recover[b] = 2; }
        e.setParams (p);
        const size_t n2 = 12 * 48000;
        std::vector<float> l (n2), r (n2);
        for (size_t i = 0; i < n2; ++i) { float a = nd (rng), b = nd (rng); l[i] = a + 0.5f * b; r[i] = a - 0.5f * b; }
        auto x = l, y = r; run (e, l, r);
        double pi = 0, po = 0;
        for (size_t i = n2 - 48000 * 3; i < n2; ++i) { pi += x[i] * x[i] + y[i] * y[i]; po += l[i] * l[i] + r[i] * r[i]; }
        const double d = 10 * std::log10 (po / pi);
        std::printf ("      Gain match with Width 160 %% / Recover 200 %%: level change %+.2f dB\n", d);
        check (std::abs (d) < 0.3, "Gain match: overall level preserved");

        // back to neutral with gain match on -> exactly transparent again
        Engine::Params q; q.gainMatch = true; e.setParams (q);
        std::vector<float> l2 (n2), r2 (n2);
        for (size_t i = 0; i < n2; ++i) { l2[i] = nd (rng); r2[i] = nd (rng); }
        auto x2 = l2, y2 = r2; run (e, l2, r2);
        bool exact = true;
        for (size_t i = n2 / 2; i < n2; ++i) if (l2[i] != x2[i] || r2[i] != y2[i]) { exact = false; break; }
        check (exact, "Gain match on, controls back to neutral: bit-identical again");
    }

    // Transient protect (fixed at 60 %): centre attacks over a partly-centred bed must not be exaggerated
    {
        auto crestChange = [&]
        {
            Engine e; e.prepare (sr); Engine::Params p; p.mode = 1;
            for (int b = 0; b < 3; ++b) p.phantomDb[b] = 6;
            e.setParams (p);
            const size_t n3 = 8 * 48000;
            std::mt19937 rg (7); std::normal_distribution<float> g1 (0, 0.1f);
            std::vector<float> l (n3), r (n3);
            std::vector<char> burst (n3, 0);
            for (size_t i = 0; i < n3; ++i)
            {
                float c = g1 (rg), a = g1 (rg), b = g1 (rg);
                float t = 0;
                if (i % 12000 < 240) { t = 8.0f * g1 (rg); burst[i] = 1; }   // 5 ms centre attack every 250 ms
                l[i] = c + 1.2f * a + t; r[i] = c + 1.2f * b + t;
            }
            auto x = l, y = r; run (e, l, r);
            const size_t D = (size_t) e.latency();
            double bi = 0, bo = 0, si = 0, so = 0;
            for (size_t i = n3 / 4; i < n3; ++i)
            {
                const double mi = 0.5 * (x[i - D] + y[i - D]), mo = 0.5 * (l[i] + r[i]);
                if (burst[i - D]) { bi += mi * mi; bo += mo * mo; }
                else if ((i - D) % 12000 > 3000) { si += mi * mi; so += mo * mo; }
            }
            const double attack = 10 * std::log10 (bo / bi), body = 10 * std::log10 (so / si);
            std::printf ("      phantom +6 dB: attacks %+.2f dB, sustained %+.2f dB -> attack emphasis %+.2f dB\n",
                         attack, body, attack - body);
            return attack - body;
        };
        const double e1 = crestChange();
        check (e1 < 0.8, "Transient protect: attacks follow the sustained boost");
    }

    // Single band: transparent at neutral (both modes), full-spectrum recovery
    for (int mode = 0; mode < 2; ++mode)
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = mode; p.singleBand = true;
        p.width[0] = 0.2; p.recover[2] = 1.8; p.phantomDb[2] = 3;   // low/high settings must be ignored in single band
        e.setParams (p);
        auto l = L0, r = R0; run (e, l, r);
        const int D = e.latency(); bool exact = true;
        for (size_t i = (size_t) D; i < n; ++i)
            if (l[i] != L0[i - (size_t) D] || r[i] != R0[i - (size_t) D]) { exact = false; break; }
        check (exact, mode ? "Single band, Linear phase: neutral middle band is bit-identical"
                           : "Single band, Zero latency: neutral middle band is bit-identical");

        Engine e2; e2.prepare (sr); Engine::Params q; q.mode = mode; q.singleBand = true; q.width[1] = 0; q.recover[1] = 1;
        e2.setParams (q);
        std::vector<float> a (n), b (n);
        for (size_t i = 0; i < n; ++i) { a[i] = nd (rng); b[i] = -a[i]; }
        auto x = a; run (e2, a, b);
        std::vector<float> mono (n); for (size_t i = 0; i < n; ++i) mono[i] = 0.5f * (a[i] + b[i]);
        const double ratio = rms (mono, n / 2, n) / rms (x, n / 2, n);
        check (ratio > 0.9 && ratio < 1.1, "Single band: anti-phase content recovered in mono");
    }

    // Bypass: bit-identical even with heavy settings
    for (int mode = 0; mode < 2; ++mode)
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = mode; p.gainMatch = true; p.outDb = 3; p.bypass = true;
        for (int b = 0; b < 3; ++b) { p.width[b] = 0.3; p.recover[b] = 1.5; p.phantomDb[b] = 2; p.autoOn[b] = true; }
        e.setParams (p);
        auto l = L0, r = R0; run (e, l, r);
        const int D = e.latency(); bool exact = true;
        for (size_t i = (size_t) D + 48000; i < n; ++i)   // after the 20 ms click-free fade from load
            if (l[i] != L0[i - (size_t) D] || r[i] != R0[i - (size_t) D]) { exact = false; break; }
        check (exact, mode ? "Bypass, Linear phase: bit-identical (latency-compensated)" : "Bypass, Zero latency: bit-identical");
    }

    // NaN safety: a NaN burst in the input must not latch the plugin into silence or noise
    for (int mode = 0; mode < 2; ++mode)
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = mode; p.width[1] = 0.5; p.autoOn[2] = true; p.phantomDb[1] = 1;
        e.setParams (p);
        std::vector<float> l (n), r (n);
        for (size_t i = 0; i < n; ++i) { l[i] = nd (rng); r[i] = nd (rng); }
        l[1000] = std::numeric_limits<float>::quiet_NaN(); r[5000] = std::numeric_limits<float>::infinity();
        for (size_t i = 0; i < n; i += 512) e.process (l.data() + i, r.data() + i, (int) std::min<size_t> (512, n - i));
        bool finite = true; double tail = 0;
        for (size_t i = n / 2; i < n; ++i) { if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) finite = false; tail += (double) l[i] * l[i]; }
        check (finite && tail > 1.0, mode ? "NaN in the input, Linear phase: recovers and keeps playing" : "NaN in the input, Zero latency: recovers and keeps playing");
    }
    // Solo: the three soloed bands add up to the full output (no phantom)
    {
        Engine::Params p; p.width[0] = 0.5; p.width[1] = 1.4; p.recover[2] = 1.6;
        std::vector<float> sumL (n, 0.0f), sumR (n, 0.0f);
        for (int s = 1; s <= 3; ++s)
        {
            Engine e; e.prepare (sr); Engine::Params q = p; q.solo = s; e.setParams (q);
            auto l = L0, r = R0; run (e, l, r);
            for (size_t i = 0; i < n; ++i) { sumL[i] += l[i]; sumR[i] += r[i]; }
        }
        Engine e; e.prepare (sr); e.setParams (p);
        auto l = L0, r = R0; run (e, l, r);
        double err = 0;
        for (size_t i = 0; i < n; ++i) err = std::max (err, std::abs ((double) sumL[i] - l[i]) + std::abs ((double) sumR[i] - r[i]));
        check (err < 1e-4, "Solo: low + mid + high solos add up to the full output");
    }

    // Mono Guard: calm on healthy wide stereo, steady correction on real anti-phase content
    {
        auto runGuard = [&] (float cw, float aw, float sign, double& corrOut, double& meanRed, double& swing)
        {
            Engine e; e.prepare (sr); Engine::Params p; p.singleBand = true; p.autoOn[1] = true; p.thr = 0.0;
            e.setParams (p);
            const size_t n4 = 10 * 48000;
            std::mt19937 rg (11); std::normal_distribution<float> g1 (0, 0.2f);
            std::vector<float> l (n4), r (n4);
            for (size_t i = 0; i < n4; ++i) { float c = g1 (rg), a = g1 (rg), b = g1 (rg);
                l[i] = cw * c + aw * a; r[i] = cw * c + sign * aw * (sign > 0 ? b : a); }
            double lo = 1, hi = 0, sum = 0; int cnt = 0;
            for (size_t i = 0; i < n4; i += 512)
            {
                e.process (l.data() + i, r.data() + i, (int) std::min<size_t> (512, n4 - i));
                if (i > n4 * 6 / 10) { const double red = e.meterAuto[1].load(); lo = std::min (lo, red); hi = std::max (hi, red); sum += red; ++cnt; }
            }
            double mm = 0, ss = 0;
            for (size_t i = n4 * 6 / 10; i < n4; ++i) { const double m = 0.5 * (l[i] + r[i]), sd = 0.5 * (l[i] - r[i]); mm += m * m; ss += sd * sd; }
            corrOut = (mm - ss) / (mm + ss); meanRed = sum / cnt; swing = hi - lo;
        };
        double c1, r1, w1, c2, r2, w2;
        runGuard (0.6f, 1.0f, 1.0f, c1, r1, w1);    // wide but healthy (corr ~ +0.15)
        std::printf ("      healthy wide stereo: corr %.2f, guard reduction %.1f %%\n", c1, r1 * 100);
        check (r1 < 0.02, "Mono Guard (Equilibre): no correction on healthy wide stereo");
        runGuard (0.5f, 1.0f, -1.0f, c2, r2, w2);   // strong anti-phase part (corr ~ -0.6)
        std::printf ("      anti-phase content: output corr %.2f, reduction %.0f %% (swing %.1f %%)\n", c2, r2 * 100, w2 * 100);
        check (std::abs (c2) < 0.1 && w2 < 0.08, "Mono Guard: steady correction to the tolerance on anti-phase content");
    }

    // Mono Guard speed: quick enough for a section change, no audible pumping on a wide hit every beat
    {
        auto guardGain = [&] (bool beat)
        {
            Engine e; e.prepare (sr); Engine::Params p; p.singleBand = true; p.autoOn[1] = true; p.thr = 0.0;
            e.setParams (p);
            std::mt19937 rg (3); std::normal_distribution<float> g1 (0, 0.15f);
            std::vector<double> gain;                                   // one value per ms
            for (int ms = 0; ms < 12000; ++ms)
            {
                const bool wide = beat ? ms % 500 < 150 : (ms >= 4000 && ms < 8000);
                float l[48], r[48];
                for (int j = 0; j < 48; ++j)
                {
                    const float m = g1 (rg) * (! beat && wide ? 0.5f : 1.0f), s = g1 (rg) * (wide ? (beat ? 1.8f : 1.0f) : 0.5f);
                    l[j] = m + s; r[j] = m - s;
                }
                e.process (l, r, 48);
                gain.push_back (1.0 - e.meterAuto[1].load());
            }
            return gain;
        };
        const auto sec = guardGain (false), hit = guardGain (true);
        const double fin = sec[7990]; int t = 4000;
        while (t < 8000 && sec[(size_t) t] > 1 - 0.9 * (1 - fin)) ++t;
        double lo = 1, hi = 0;
        for (size_t i = 6000; i < hit.size(); ++i) { lo = std::min (lo, hit[i]); hi = std::max (hi, hit[i]); }
        const double pump = 20 * std::log10 (hi / lo);
        std::printf ("      section change: 90 %% corrected in %d ms; wide hit every beat (120 BPM): side moves %.2f dB\n", t - 4000, pump);
        check (t - 4000 < 1000 && pump < 0.8, "Mono Guard: corrects within 1 s, no pumping on rhythmic width");
    }

    // Recover image symmetry: Width 50 % + Recover on anti-phase tones, left vs right level
    {
        auto tilt = [&] (int mode, double f)
        {
            Engine e; e.prepare (sr); Engine::Params p; p.mode = mode;
            for (int b = 0; b < 3; ++b) { p.width[b] = 0.5; p.recover[b] = 1; }
            e.setParams (p);
            const size_t n5 = 3 * 48000;
            std::vector<float> l (n5), r (n5);
            for (size_t i = 0; i < n5; ++i) { l[i] = 0.3f * (float) std::sin (2 * dmr::kPi * f * i / sr); r[i] = -l[i]; }
            run (e, l, r);
            return 20 * std::log10 (rms (l, n5 / 2, n5) / rms (r, n5 / 2, n5));
        };
        double worstZ = 0, worstL = 0;
        for (double f : { 40.0, 100.0, 500.0, 2000.0, 8000.0, 15000.0 })
        {
            const double z = tilt (0, f), li = tilt (1, f);
            std::printf ("      %5.0f Hz: L/R imbalance %+.2f dB zero latency, %+.2f dB linear phase\n", f, z, li);
            worstZ = std::max (worstZ, std::abs (z)); worstL = std::max (worstL, std::abs (li));
        }
        check (worstL < 0.2, "Linear phase: Recover keeps the image symmetric (true 90-degree rotation)");
        check (worstZ < 0.3, "Zero latency: Recover keeps the image symmetric (Niemitalo 90-degree pair)");
    }

    // Moving a crossover in Linear phase: crossfade between kernel sets, no click
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = 1; p.width[0] = 0; p.recover[0] = 1;
        e.setParams (p);
        const size_t n6 = 3 * 48000;
        std::vector<float> l (n6), r (n6);
        for (size_t i = 0; i < n6; ++i)
        {
            const double a = 0.25 * std::sin (2 * dmr::kPi * 110 * i / sr), b = 0.25 * std::sin (2 * dmr::kPi * 330 * i / sr);
            l[i] = (float) (a + b); r[i] = (float) (0.2 * a - b);
        }
        double maxJump = 0, steadyJump = 0;
        float prevL = 0;
        for (size_t i = 0; i < n6; i += 256)
        {
            if (i >= n6 / 3 && i < n6 / 3 + 256) { p.f1 = 500; e.setParams (p); }   // crossover jumps 180 -> 500 Hz
            e.process (l.data() + i, r.data() + i, (int) std::min<size_t> (256, n6 - i));
            for (size_t k = i; k < std::min (n6, i + 256); ++k)
            {
                const double j = std::abs ((double) l[k] - prevL); prevL = l[k];
                if (k > 48000 / 2 && k < n6 / 3) steadyJump = std::max (steadyJump, j);
                if (k >= n6 / 3) maxJump = std::max (maxJump, j);
            }
        }
        std::printf ("      crossover move: max step %.4f (steady %.4f)\n", maxJump, steadyJump);
        check (maxJump < steadyJump * 1.6, "Linear phase: moving a crossover is click-free");
    }

    // Switching mode during playback: fade out / in, no click, then bit-exact again
    {
        Engine e; e.prepare (sr); Engine::Params p; e.setParams (p);
        const size_t n7 = 2 * 48000;
        std::vector<float> l (n7), r (n7);
        for (size_t i = 0; i < n7; ++i) { l[i] = 0.5f * (float) std::sin (2 * dmr::kPi * 100 * i / sr); r[i] = 0.5f * (float) std::sin (2 * dmr::kPi * 150 * i / sr); }
        auto x = l, y = r;
        double maxJump = 0; float prev = 0;
        for (size_t i = 0; i < n7; i += 256)
        {
            if (i == 48000 / 4 * 256 / 256 - (48000 / 4) % 256) { p.mode = 1; e.setParams (p); }
            e.process (l.data() + i, r.data() + i, (int) std::min<size_t> (256, n7 - i));
            for (size_t k = i; k < std::min (n7, i + 256); ++k) { maxJump = std::max (maxJump, (double) std::abs (l[k] - prev)); prev = l[k]; }
        }
        const int D = e.latency(); bool exact = true;
        for (size_t i = n7 / 2; i < n7; ++i) if (l[i] != x[i - (size_t) D] || r[i] != y[i - (size_t) D]) { exact = false; break; }
        std::printf ("      mode switch: max step %.4f (signal max step %.4f)\n", maxJump, 0.5 * 2 * dmr::kPi * 100 / sr);
        check (maxJump < 0.012 && exact, "Mode switch during playback: click-free, then bit-identical with the new latency");
    }

    // Recover "power" logic (linear phase, above 100 %): a narrowed panned source keeps its stereo weight, flat
    {
        auto panned = [&] (double recover, double f, double& stereoDb, double& monoDb)
        {
            Engine e; e.prepare (sr); Engine::Params p; p.mode = 1;
            for (int b = 0; b < 3; ++b) { p.width[b] = 0; p.recover[b] = recover; }
            e.setParams (p);
            const size_t n8 = 3 * 48000;
            std::vector<float> l (n8), r (n8, 0.0f);
            for (size_t i = 0; i < n8; ++i) l[i] = 0.3f * (float) std::sin (2 * dmr::kPi * f * i / sr);   // hard-left tone
            auto x = l; run (e, l, r);
            double po = 0, pi = 0, pm = 0, pmi = 0;
            for (size_t i = n8 / 2; i < n8; ++i)
            {
                po += (double) l[i] * l[i] + (double) r[i] * r[i]; pi += (double) x[i] * x[i];
                const double m = 0.5 * (l[i] + r[i]); pm += m * m; pmi += 0.25 * x[i] * x[i];
            }
            stereoDb = 10 * std::log10 (po / pi); monoDb = 10 * std::log10 (pm / pmi);
        };
        double worst100 = 0, worst200 = 0;
        for (double f : { 60.0, 300.0, 1500.0, 6000.0 })
        {
            double s1, m1, s2, m2;
            panned (1.0, f, s1, m1); panned (2.0, f, s2, m2);
            std::printf ("      hard-left %5.0f Hz, Width 0: Recover 100 %% stereo %+.2f dB mono %+.2f dB | 200 %% stereo %+.2f dB mono %+.2f dB\n", f, s1, m1, s2, m2);
            worst100 = std::max (worst100, std::abs (m1));
            worst200 = std::max (worst200, std::abs (s2));
        }
        check (worst100 < 0.3, "Recover 100 %: mono level of a panned source unchanged");
        check (worst200 < 0.3, "Recover 200 % (linear phase, power): narrowed panned source keeps its stereo weight, flat across frequency");
    }

    // Phantom centre never touches the low end (below the Low/Mid crossover)
    {
        auto gainAt = [&] (double f)
        {
            Engine e; e.prepare (sr); Engine::Params p; p.mode = 1; p.phantomDb[1] = 6; p.phantomDb[2] = 6;
            e.setParams (p);
            const size_t n9 = 3 * 48000;
            std::vector<float> l (n9), r (n9);
            for (size_t i = 0; i < n9; ++i) { l[i] = 0.3f * (float) std::sin (2 * dmr::kPi * f * i / sr); r[i] = l[i]; }
            auto x = l; run (e, l, r);
            return 20 * std::log10 (rms (l, n9 / 2, n9) / rms (x, n9 / 2, n9));
        };
        const double g50 = gainAt (50), g90 = gainAt (90), g1k = gainAt (1000);
        std::printf ("      phantom +6 dB (mid/high), centred tones: 50 Hz %+.2f dB, 90 Hz %+.2f dB, 1 kHz %+.2f dB\n", g50, g90, g1k);
        check (std::abs (g50) < 0.05 && std::abs (g90) < 0.1 && std::abs (g1k - 6) < 0.15, "Phantom centre: low end excluded, mids follow the gain");
    }

    // Zero latency: leaving / returning to neutral fades in and out of the rotated path without a click
    {
        Engine e; e.prepare (sr); Engine::Params p; e.setParams (p);
        const size_t n6 = 2 * 48000;
        std::vector<float> l (n6), r (n6);
        for (size_t i = 0; i < n6; ++i) { l[i] = 0.5f * (float) std::sin (2 * dmr::kPi * 1000.0 * i / sr); r[i] = 0.5f * (float) std::sin (2 * dmr::kPi * 1000.0 * i / sr + 1.0); }
        auto x = l;
        double maxJump = 0, sigJump = 0;
        for (size_t i = 0; i < n6; i += 256)
        {
            if (i == n6 / 4)     { p.width[1] = 0.5; e.setParams (p); }
            if (i == 3 * n6 / 4) { p.width[1] = 1.0; e.setParams (p); }
            e.process (l.data() + i, r.data() + i, 256);
        }
        for (size_t i = 1; i < n6; ++i) { maxJump = std::max (maxJump, (double) std::abs (l[i] - l[i - 1])); sigJump = std::max (sigJump, (double) std::abs (x[i] - x[i - 1])); }
        bool exact = true; for (size_t i = n6 - 4800; i < n6; ++i) if (l[i] != x[i]) { exact = false; break; }
        std::printf ("      zero latency, path fade: max step %.4f (signal %.4f)\n", maxJump, sigJump);
        check (maxJump < sigJump * 1.2 && exact, "Zero latency: click-free fade to the rotated path, bit-identical again at neutral");
    }

    std::printf (fails ? "\n%d check(s) failed\n" : "\nall checks passed\n", fails);
    return fails ? 1 : 0;
}
