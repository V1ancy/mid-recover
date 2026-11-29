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

    std::printf (fails ? "\n%d check(s) failed\n" : "\nall checks passed\n", fails);
    return fails ? 1 : 0;
}
