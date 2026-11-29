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
        check (std::abs (20 * std::log10 (g) - 6) < 0.1, "Phantom centre: centre source follows the gain");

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

    // Gain match: Center +6 dB on a centre-heavy mix keeps the overall level
    {
        Engine e; e.prepare (sr); Engine::Params p; p.gainMatch = true;
        for (int b = 0; b < 3; ++b) p.centerDb[b] = 6;
        e.setParams (p);
        const size_t n2 = 12 * 48000;
        std::vector<float> l (n2), r (n2);
        for (size_t i = 0; i < n2; ++i) { float a = nd (rng), b = nd (rng); l[i] = a + 0.5f * b; r[i] = a - 0.5f * b; }
        auto x = l, y = r; run (e, l, r);
        double pi = 0, po = 0;
        for (size_t i = n2 - 48000 * 3; i < n2; ++i) { pi += x[i] * x[i] + y[i] * y[i]; po += l[i] * l[i] + r[i] * r[i]; }
        const double d = 10 * std::log10 (po / pi);
        std::printf ("      Gain match with Center +6 dB: level change %+.2f dB\n", d);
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

    // Transient protect: centre attacks over a partly-centred bed must not be exaggerated
    {
        auto crestChange = [&] (double protect)
        {
            Engine e; e.prepare (sr); Engine::Params p; p.mode = 1; p.transient = protect;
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
            std::printf ("      protect %3.0f %%: attacks %+.2f dB, sustained %+.2f dB -> attack emphasis %+.2f dB\n",
                         protect * 100, attack, body, attack - body);
            return attack - body;
        };
        const double e0 = crestChange (0.0), e1 = crestChange (1.0);
        check (e1 < 0.25 * e0 && e1 < 0.4, "Transient protect: attacks follow the sustained boost");
    }

    // Single band: transparent at neutral (both modes), full-spectrum recovery
    for (int mode = 0; mode < 2; ++mode)
    {
        Engine e; e.prepare (sr); Engine::Params p; p.mode = mode; p.singleBand = true;
        p.width[0] = 0.2; p.centerDb[2] = 6;   // low/high settings must be ignored in single band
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

    std::printf (fails ? "\n%d check(s) failed\n" : "\nall checks passed\n", fails);
    return fails ? 1 : 0;
}
