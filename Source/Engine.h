// Mid Recover - DSP engine (no framework dependency)
//
// Architecture "null at neutral": the dry L/R signal is never filtered.
// Every processing stage only ADDS a correction (gain - 1) * component,
// so with every control at neutral the output is bit-identical to the input
// (delayed by the reported latency in Linear phase mode).
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

namespace dmr
{
using cd = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- FFT (radix-2, unscaled inverse)
class FFT
{
public:
    void init (int size)
    {
        n = size;
        int lg = 0;
        while ((1 << lg) < n) ++lg;
        rev.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < lg; ++b)
                if (i & (1 << b)) r |= 1 << (lg - 1 - b);
            rev[(size_t) i] = r;
        }
        tw.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i)
            tw[(size_t) i] = std::polar (1.0, -2.0 * kPi * i / n);
    }

    void run (cd* a, bool inverse) const
    {
        for (int i = 0; i < n; ++i)
            if (i < rev[(size_t) i]) std::swap (a[i], a[rev[(size_t) i]]);

        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    cd w = tw[(size_t) (j * step)];
                    if (inverse) w = std::conj (w);
                    const cd u = a[i + j], v = a[i + j + half] * w;
                    a[i + j] = u + v;
                    a[i + j + half] = u - v;
                }
        }
    }

private:
    int n = 0;
    std::vector<int> rev;
    std::vector<cd> tw;
};

// ---------------------------------------------------------------- small filters
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void lowpass (double f, double q, double sr)
    {
        const double w = 2 * kPi * f / sr, cs = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = (1 - cs) * 0.5 / a0; b1 = (1 - cs) / a0; b2 = b0; a1 = -2 * cs / a0; a2 = (1 - al) / a0;
    }
    double operator() (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

struct Allpass2
{
    double c = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void set (double a) { c = a * a; }
    double operator() (double x)
    {
        const double y = c * (x + y2) - x2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
    void reset() { x1 = x2 = y1 = y2 = 0; }
};

// zero-latency complementary crossover: lo + mi + hi == input exactly
struct ComplementaryXO
{
    Biquad l, h;
    double lo = 0, mi = 0, hi = 0;
    void set (double f1, double f2, double sr) { l.lowpass (f1, std::sqrt (0.5), sr); h.lowpass (f2, std::sqrt (0.5), sr); }
    void run (double x) { lo = l (x); const double r = x - lo; mi = h (r); hi = r - mi; }
    void reset() { l.reset(); h.reset(); lo = mi = hi = 0; }
};

struct Globals { double ksm, kenv, att, rel, thr, kg; };   // kg: Mono Guard measurement window

// ---------------------------------------------------------------- one band of M/S processing
struct Band
{
    double em = 0, es = 0, ems = 0, om = 0, os = 0;
    double aw = 1, ws = 1, rs = 1, ci = 1, co = 1;
    double dm = 0, ds = 0, dl = 0;
    double gEm = 0, gEs = 0, gEms = 0;   // Mono Guard measurement (window follows the Reaction setting)
    Allpass2 ap[4];

    Band()
    {
        // chain A of Niemitalo's 90-degree pair (the dry path runs through chain B, see Engine::process)
        const double k[4] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 };
        for (int i = 0; i < 4; ++i) ap[i].set (k[i]);
    }

    void reset()
    {
        em = es = ems = om = os = 0;
        aw = ws = rs = 1; ci = co = 1; dm = ds = dl = 0;
        gEm = gEs = gEms = 0;
        for (auto& a : ap) a.reset();
    }

    static void smooth (double& v, double target, double k)
    {
        v += (target - v) * k;
        if (std::abs (target - v) < 1e-6) v = target;   // lands exactly on target -> exact null
    }

    // widest guard factor (0..1) keeping corr_out = (Mo - So) / (Mo + So) >= thr
    double guardTarget (double thr, bool power) const
    {
        const double k = (1 + thr) / (1 - thr);                                 // Mo >= k * So
        const double esp = std::max (0.0, gEs - (gEm > 1e-12 ? gEms * gEms / gEm : 0.0));   // side part that cancels
        const double rc = std::min (rs, 1.0), ex = std::max (0.0, rs - 1.0);
        auto ok = [&] (double u)                                                 // u = effective width
        {
            const double inj = rc * (1 - std::min (u, 1.0)) + ex;
            const double pw = power ? ex * (1 - std::min (u, 1.0)) : 0.0;           // power part: correlated side folded back
            const double al = gEm > 1e-12 ? gEms / gEm : 0.0;
            const double mo = gEm + inj * inj * esp + pw * pw * al * al * gEm;
            return mo - k * u * u * gEs;
        };
        if (ws <= 0 || ok (ws) >= 0) return 1.0;
        double lo = 0, hi = ws;                                                  // ok(lo) >= 0 > ok(hi)
        if (ok (0) < 0) return 0.0;
        for (int i = 0; i < 14; ++i) { const double mid = 0.5 * (lo + hi); (ok (mid) >= 0 ? lo : hi) = mid; }
        return lo / ws;
    }

    // hm / hs: 90-degree rotated mid / side of the band (Linear phase only, useH = true)
    void run (double m, double s, double wt, double rt, bool autoOn, const Globals& g,
              double hm = 0, double hs = 0, bool useH = false)
    {
        smooth (ws, wt, g.ksm); smooth (rs, rt, g.ksm);

        em  += (m * m - em) * g.kenv;
        es  += (s * s - es) * g.kenv;
        ems += (m * s - ems) * g.kenv;
        ci = (em - es) / (em + es + 1e-12);

        // Mono Guard: proportional. From the (slow) band energies, compute the widest width that keeps
        // the output correlation at the tolerance, taking into account what Recover folds back, then glide to it.
        gEm  += (m * m - gEm) * g.kg;
        gEs  += (s * s - gEs) * g.kg;
        gEms += (m * s - gEms) * g.kg;
        if (autoOn && gEm + gEs > 1e-9)
        {
            const double target = guardTarget (g.thr, useH);
            aw += (target - aw) * (target < aw ? g.att : g.rel);
        }
        else
        {
            aw += (1 - aw) * g.rel;
            if (1 - aw < 1e-6) aw = 1;
        }

        const double we = ws * aw;

        // only the part of the side NOT correlated with the mid really vanishes in mono:
        // that part is recovered, decorrelated, into the mid.
        const double al = std::clamp (ems / (em + 1e-12), -1.0, 1.0);
        double sp = s - al * m;
        for (auto& a : ap) sp = a (sp);           // zero latency: chain A (+1 sample in Engine) = dry chain B rotated by 90 degrees
        if (useH) sp = hs - al * hm;             // linear phase: exact 90-degree rotation -> symmetric image
        // up to 100 %: fold back the side removed by Width / Mono Guard.
        // above 100 %: extra mono reinforcement of the cancelling part, even at full width.
        double inj = (std::min (rs, 1.0) * std::max (0.0, 1 - we) + std::max (0.0, rs - 1.0)) * sp;
        // linear phase, Recover above 100 %: "power" logic as well. The correlated part of the removed side
        // (panned sources) is also folded back, rotated by 90 degrees, so what is narrowed keeps its stereo
        // weight. At 200 % the whole removed side is recovered. Not possible cleanly at zero latency (combing).
        if (useH && rs > 1.0)
            inj += (rs - 1.0) * std::max (0.0, 1 - we) * al * hm;

        dm = inj;
        ds = (we - 1) * s;
        dl = inj;

        const double mo = m + dm, so = s + ds;
        om += (mo * mo - om) * g.kenv;
        os += (so * so - os) * g.kenv;
        co = (om - os) / (om + os + 1e-12);
    }
};

// ---------------------------------------------------------------- engine
class Engine
{
public:
    struct Params
    {
        double f1 = 180, f2 = 2500;
        double width[3] { 1, 1, 1 }, recover[3] { 1, 1, 1 }, phantomDb[3] {};
        bool autoOn[3] {};
        double thr = 0.0, outDb = 0;
        int monitor = 0;   // 0 stereo, 1 mono check, 2 recovered only, 3 phantom centre only
        int mode = 0;      // 0 zero latency, 1 linear phase
        bool gainMatch = false;
        bool singleBand = false;   // full spectrum: only the middle band's controls are used
        bool bypass = false;       // latency-compensated, click-free bypass
        int solo = 0;              // 0 off, 1 low, 2 mid, 3 high
    };

    // fixed voicing (former user controls, frozen at the values that work in mastering)
    static constexpr double kGuardMs = 150.0;    // Mono Guard: slow, invisible correction that follows the song
    static constexpr double kFocus = 4.0;        // phantom centre selectivity
    static constexpr double kTransient = 0.6;    // phantom centre transient protect (0..1)

    std::atomic<float> meterIn[3], meterOut[3], meterAuto[3], meterGainMatchDb, meterCorr;

    // output samples for the vectorscope (written by the audio thread, read by the GUI)
    static constexpr int scopeSize = 8192;
    float scopeL[scopeSize] {}, scopeR[scopeSize] {};
    std::atomic<int> scopeWrite { 0 };

    Engine()
    {
        for (int b = 0; b < 3; ++b) { meterIn[b] = 1; meterOut[b] = 1; meterAuto[b] = 0; }
        meterGainMatchDb = 0; meterCorr = 1;
    }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int mult = sr > 100000 ? 4 : sr > 50000 ? 2 : 1;
        N  = 8192 * mult;          // FIR engine FFT size
        L  = 3072 * mult - 1;      // band FIR length (odd, symmetric)
        c  = (L - 1) / 2;          // band FIR centre
        Lh = 3072 * mult - 1;      // Hilbert FIR length (odd): long enough to rotate down to ~25 Hz
        ch = (Lh - 1) / 2;         // Hilbert centre
        Ns = 4096 * mult;          // STFT size (phantom centre)
        H  = Ns / 4;               // hop, 75 % overlap
        B  = Ns - c - ch;          // block size so that FIR latency == STFT latency
        D  = B + c + ch;           // total latency in Linear phase mode (== Ns)
        const int kernelLen = L + Lh - 1;
        needBlocks = (kernelLen - 2) / B + 2;   // blocks before a freshly started kernel set is exact
        xfLen = 2 * B;

        fftN.init (N); fftS.init (Ns);
        kh1.assign ((size_t) L, 0.0); kh2.assign ((size_t) L, 0.0); tmpK.assign ((size_t) N, 0.0);
        designHilbert();
        for (auto& set : ola) { for (auto& k : set.K) k.assign ((size_t) N, 0.0); for (auto& a : set.A) a.assign ((size_t) N, 0.0); }
        W.assign ((size_t) N, 0.0); T.assign ((size_t) N, 0.0);
        inM.assign ((size_t) B, 0.0); inS.assign ((size_t) B, 0.0);
        dlyL.assign ((size_t) D, 0.0); dlyR.assign ((size_t) D, 0.0);

        const size_t nb = (size_t) Ns / 2 + 1;
        Zs.assign ((size_t) Ns, 0.0); stL.assign ((size_t) Ns, 0.0); stR.assign ((size_t) Ns, 0.0); acc.assign ((size_t) Ns, 0.0);
        pLL.assign (nb, 0.0); pRR.assign (nb, 0.0); pLR.assign (nb, 0.0); mask.assign (nb, 0.0); midSpec.assign (nb, 0.0);
        pMM.assign (nb, 0.0); instMM.assign (nb, 0.0); tw.assign (nb, 1.0); csInst.assign (nb + 1, 0.0); csAvg.assign (nb + 1, 0.0);
        wLo.assign (nb, 0.0); wMi.assign (nb, 0.0); wHi.assign (nb, 0.0);
        win.resize ((size_t) Ns);
        for (int i = 0; i < Ns; ++i) win[(size_t) i] = std::sqrt (0.5 - 0.5 * std::cos (2 * kPi * i / Ns));
        psc = 0.5 / Ns;                       // unscaled ifft (1/N) * Hann overlap sum at 75 % (1/2)
        psa = std::exp (-H / (0.06 * sr));    // 60 ms spectral smoothing
        pta = std::exp (-H / (0.15 * sr));    // 150 ms reference level for transient protect

        kgm  = 1 - std::exp (-1 / (3.0 * sr));   // gain match: 3 s loudness averaging
        kgs  = 1 - std::exp (-1 / (0.3 * sr));   // gain match: gain glide
        gmIn = gmOut = 0; gm = 1;
        kfade = 1 - std::exp (-1 / (0.02 * sr));
        act = P.bypass ? 0.0 : 1.0;
        cLL = cRR = cLR = 0; sw = 0;
        ksm  = 1 - std::exp (-1 / (0.02 * sr));
        kenv = 1 - std::exp (-1 / (0.05 * sr));
        modeStep = 1.0 / (0.01 * sr);            // 10 ms fades when the mode changes
        katt = 1 - std::exp (-1 / (kGuardMs * 0.001 * sr));   // Mono Guard: glide 150 ms; 90 % of the correction in ~0.8 s, window included
        krel = 1 - std::exp (-1 / (kGuardMs * 0.004 * sr));   // glide 600 ms; 90 % released in ~1.5 s
        kgw  = 1 - std::exp (-1 / (kGuardMs * 0.0015 * sr));  // measurement window ~225 ms
        g.ksm = ksm; g.kenv = kenv; g.att = katt; g.rel = krel; g.kg = kgw;

        for (auto& b : band) b.reset();
        xM.reset(); xS.reset();
        resetPair();
        kq = 1 - std::exp (-1 / (0.03 * sr));   // 30 ms fade into / out of the rotated path
        zf1 = P.f1; zf2 = std::max (P.f2, P.f1 * 2);
        fresh = true;
        enterMode (P.mode);
        modeState = 0; modeGain = 1;
    }

    void setParams (const Params& p)
    {
        P = p;
        ff2 = std::max (p.f2, p.f1 * 2);
        if (fresh && p.mode != activeMode) enterMode (p.mode);   // nothing played yet: switch at once
        if (std::abs (p.f1 - wf1) > 0.01 || std::abs (ff2 - wf2) > 0.01 || p.singleBand != wSingle)
        { designWeights(); wf1 = p.f1; wf2 = ff2; wSingle = p.singleBand; }

        for (int b = 0; b < 3; ++b)
        {
            gw[b] = p.width[b];
            gr[b] = p.recover[b];
            gp[b] = std::pow (10.0, p.phantomDb[b] / 20.0) - 1.0;   // exactly 0 at 0 dB
            if (p.singleBand && b != 1) { gw[b] = 1; gr[b] = 1; gp[b] = 0; }
        }
        g.ksm = ksm; g.kenv = kenv; g.thr = p.thr;
        g.att = katt; g.rel = krel; g.kg = kgw;
        og = std::pow (10.0, p.outDb / 20.0);

        neutral = true;
        for (int b = 0; b < 3; ++b)
            if ((! p.singleBand || b == 1)
                && (p.width[b] != 1.0 || p.recover[b] > 1.0 || p.phantomDb[b] != 0.0 || p.autoOn[b]))
                neutral = false;
        if (p.bypass) neutral = true;   // nothing is added: gain match stays at unity
        if (fresh) qz = neutral ? 0.0 : 1.0;   // nothing played yet: start directly on the right path
    }

    int latency() const { return activeMode == 1 ? D : 0; }

    void process (float* left, float* right, int numSamples)
    {
        fresh = false;

        // zero-latency crossover: glide the frequencies instead of jumping (no zipper when they move)
        zf1 += (P.f1 - zf1) * 0.3; zf2 += (ff2 - zf2) * 0.3;
        if (std::abs (P.f1 - zf1) < 0.01) zf1 = P.f1;
        if (std::abs (ff2 - zf2) < 0.01) zf2 = ff2;
        xM.set (zf1, zf2, sr); xS.set (zf1, zf2, sr);

        if (P.mode != activeMode && modeState == 0) modeState = 1;   // fade out, switch, fade in

        for (int t = 0; t < numSamples; ++t)
        {
            const double inL = left[t], inR = right[t];
            const double m = (inL + inR) * 0.5, s = (inL - inR) * 0.5;
            double lm, ls, mm, ms, hm, hs, dryL, dryR, pcd = 0;
            double rl[2] {}, rm[2] {}, rh[2] {};   // 90-degree rotated (mid, side) per band
            const bool linear = activeMode == 1;

            if (! linear)
            {
                xM.run (m); xS.run (s);
                lm = xM.lo; mm = xM.mi; hm = xM.hi;
                ls = xS.lo; ms = xS.mi; hs = xS.hi;
                dryL = inL; dryR = inR;
            }
            else
            {
                inM[(size_t) pos] = m; inS[(size_t) pos] = s;
                const auto& cs = ola[cur].A;
                double x = 0;
                if (warm >= 0 && warmBlocks >= needBlocks) x = (double) xfPos / xfLen;   // crossfade to new kernels
                auto rd = [&] (int k)
                {
                    cd v = cs[k][(size_t) pos];
                    if (x > 0) v += (ola[warm].A[k][(size_t) pos] - v) * x;
                    return v;
                };
                const cd b0 = rd (0), b1 = rd (1), b2 = rd (2), r0 = rd (3), r1 = rd (4), r2 = rd (5);
                lm = b0.real(); ls = b0.imag(); mm = b1.real(); ms = b1.imag(); hm = b2.real(); hs = b2.imag();
                rl[0] = r0.real(); rl[1] = r0.imag(); rm[0] = r1.real(); rm[1] = r1.imag(); rh[0] = r2.real(); rh[1] = r2.imag();
                if (warm >= 0 && warmBlocks >= needBlocks && ++xfPos >= xfLen) { cur = warm; warm = -1; }

                dryL = dlyL[(size_t) dpos]; dryR = dlyR[(size_t) dpos];
                dlyL[(size_t) dpos] = inL; dlyR[(size_t) dpos] = inR;
                if (++dpos >= D) dpos = 0;
                if (++pos >= B) { linearBlock(); pos = 0; }

                stL[(size_t) (Ns - H + hp)] = inL; stR[(size_t) (Ns - H + hp)] = inR;
                pcd = acc[(size_t) hp];
                if (++hp >= H) { phantomFrame(); hp = 0; }
            }

            if (P.singleBand)
            {
                // full spectrum through the middle band (dry is already latency-aligned in both modes)
                mm = (dryL + dryR) * 0.5; ms = (dryL - dryR) * 0.5;
                rm[0] += rl[0] + rh[0]; rm[1] += rl[1] + rh[1];   // band rotations add up to the full-band one
                lm = ls = hm = hs = 0;
            }

            band[0].run (lm, ls, gw[0], gr[0], P.autoOn[0] && ! P.singleBand, g, rl[0], rl[1], linear);
            band[1].run (mm, ms, gw[1], gr[1], P.autoOn[1], g, rm[0], rm[1], linear);
            band[2].run (hm, hs, gw[2], gr[2], P.autoOn[2] && ! P.singleBand, g, rh[0], rh[1], linear);

            const double dM = band[0].dm + band[1].dm + band[2].dm;
            const double dS = band[0].ds + band[1].ds + band[2].ds;

            // bypass (click-free fade) simply scales the corrections
            const double tAct = P.bypass ? 0.0 : 1.0;
            act += (tAct - act) * kfade;  if (std::abs (tAct - act) < 1e-6) act = tAct;
            const double amt = act;

            // a: dry + width correction (+ phantom centre), b: Recover injection (mono)
            double aL = dryL + amt * (dS + pcd), aR = dryR + amt * (pcd - dS), bInj = amt * dM;

            int mon = P.monitor;
            if (P.bypass && mon >= 2) mon = 0;

            // solo: listen to one band only (processed, without phantom centre)
            if (P.solo > 0 && ! P.singleBand)
            {
                const int b = P.solo - 1;
                const double bm = b == 0 ? lm : b == 1 ? mm : hm;
                const double bs = (b == 0 ? ls : b == 1 ? ms : hs) + amt * band[b].ds;
                aL = bm + bs; aR = bm - bs; bInj = amt * band[b].dm;
            }

            double oL, oR;
            if (! linear)
            {
                // B chain on the dry path keeps running so that the fade never starts from a cold filter
                double xl = aL, xr = aR;
                for (int i = 0; i < 4; ++i) { xl = apBL[i] (xl); xr = apBR[i] (xr); }
                const double inj = zInj; zInj = bInj;              // chain A + 1 sample
                const double qt = neutral ? 0.0 : 1.0;
                qz += (qt - qz) * kq; if (std::abs (qt - qz) < 1e-6) qz = qt;
                if (qz == 0.0)      { oL = aL + bInj; oR = aR + bInj; }   // neutral: exact dry
                else if (qz == 1.0) { oL = xl + inj;  oR = xr + inj; }
                else
                {
                    oL = aL + bInj + qz * (xl + inj - aL - bInj);
                    oR = aR + bInj + qz * (xr + inj - aR - bInj);
                }
            }
            else { oL = aL + bInj; oR = aR + bInj; }   // linear phase: exact Hilbert rotation already in bInj

            // gain match: slow loudness comparison processed vs dry (latency-aligned)
            gmIn  += (dryL * dryL + dryR * dryR - gmIn) * kgm;
            gmOut += (oL * oL + oR * oR - gmOut) * kgm;
            double target = 1.0;
            if (P.gainMatch && ! neutral)
                target = (gmIn > 1e-10 && gmOut > 1e-10) ? std::clamp (std::sqrt (gmIn / gmOut), 0.25, 4.0) : gm;
            gm += (target - gm) * kgs;
            if (std::abs (target - gm) < 1e-7) gm = target;   // lands exactly on 1 at neutral

            double gTot = (mon <= 1 ? gm : 1.0) * og;
            if (act != 1.0) gTot = 1.0 + act * (gTot - 1.0);   // bypass also fades gain match / output to unity
            if (gTot != 1.0) { oL *= gTot; oR *= gTot; }

            // mode change: 10 ms fade out, switch, wait for the new engine to fill, 10 ms fade in
            if (modeState != 0)
            {
                if (modeState == 1)
                {
                    modeGain -= modeStep;
                    if (modeGain <= 0) { modeGain = 0; enterMode (P.mode); modeHold = activeMode == 1 ? D : 0; modeState = 2; }
                }
                else if (modeHold > 0) --modeHold;
                else { modeGain += modeStep; if (modeGain >= 1) { modeGain = 1; modeState = 0; } }
                oL *= modeGain; oR *= modeGain;
            }

            // analysis of what is heard in stereo
            cLL += (oL * oL - cLL) * kenv; cRR += (oR * oR - cRR) * kenv; cLR += (oL * oR - cLR) * kenv;
            scopeL[sw] = (float) oL; scopeR[sw] = (float) oR; sw = (sw + 1) & (scopeSize - 1);

            if (mon == 1) { oL = (oL + oR) * 0.5; oR = oL; }
            else if (mon == 2) { oL = (band[0].dl + band[1].dl + band[2].dl) * og * modeGain; oR = oL; }
            else if (mon == 3) { oL = pcd * og * modeGain; oR = oL; }

            left[t] = (float) oL; right[t] = (float) oR;
        }
        // safety: a NaN / inf reaching the input (broken upstream plugin) would poison the filter
        // states forever. Detect it once per block, silence the block and restart clean.
        if (! std::isfinite (cLL + cRR + cLR + gmOut + zInj + apBL[3].y1 + apBR[3].y1 + band[0].es + band[1].es + band[2].es
                             + band[0].em + band[1].em + band[2].em + xM.l.z1 + xS.l.z1 + xM.h.z1 + xS.h.z1))
        {
            std::fill (left, left + numSamples, 0.0f);
            std::fill (right, right + numSamples, 0.0f);
            recoverFromNaN();
        }

        scopeWrite.store (sw);
        meterCorr = (float) (cLR / std::sqrt (cLL * cRR + 1e-20));

        for (int b = 0; b < 3; ++b)
        {
            meterIn[b] = (float) band[b].ci;
            meterOut[b] = (float) band[b].co;
            meterAuto[b] = (float) (1 - band[b].aw);
        }
        meterGainMatchDb = (float) (20.0 * std::log10 (gm));
    }

private:
    struct KernelSet
    {
        std::vector<cd> K[6], A[6];   // 0-2: bands (delayed by ch), 3-5: bands rotated by 90 degrees
        double f1 = -1, f2 = -1;
    };

    void recoverFromNaN()
    {
        for (auto& b : band) b.reset();
        xM.reset(); xS.reset();
        resetPair();
        cLL = cRR = cLR = 0; gmIn = gmOut = 0; gm = 1;
        std::fill (scopeL, scopeL + scopeSize, 0.0f); std::fill (scopeR, scopeR + scopeSize, 0.0f);
        if (activeMode == 1) enterMode (1);   // clears the FIR / STFT buffers
        else { std::fill (acc.begin(), acc.end(), 0.0); }
    }

    void resetPair()
    {
        const double k[4] = { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };   // chain B
        for (int i = 0; i < 4; ++i) { apBL[i].set (k[i]); apBR[i].set (k[i]); apBL[i].reset(); apBR[i].reset(); }
        zInj = 0;
    }

    void enterMode (int mode)
    {
        activeMode = mode;
        if (mode == 0) { resetPair(); for (auto& b : band) for (auto& a : b.ap) a.reset(); }
        if (mode == 1)
        {
            resetLinear();
            designKernels (ola[cur]);
            warm = -1;
        }
    }

    void resetLinear()
    {
        for (auto& set : ola) for (auto& a : set.A) std::fill (a.begin(), a.end(), cd (0));
        std::fill (inM.begin(), inM.end(), 0.0); std::fill (inS.begin(), inS.end(), 0.0);
        std::fill (dlyL.begin(), dlyL.end(), 0.0); std::fill (dlyR.begin(), dlyR.end(), 0.0);
        std::fill (stL.begin(), stL.end(), 0.0); std::fill (stR.begin(), stR.end(), 0.0);
        std::fill (acc.begin(), acc.end(), 0.0);
        std::fill (pLL.begin(), pLL.end(), 0.0); std::fill (pRR.begin(), pRR.end(), 0.0); std::fill (pLR.begin(), pLR.end(), 0.0);
        std::fill (pMM.begin(), pMM.end(), 0.0);
        pos = dpos = hp = 0; warm = -1;
    }

    // linear-phase complementary band kernels (low + mid + high == pure delay) and their
    // 90-degree rotated versions (band * Hilbert FIR), all centred on the same delay c + ch
    void designKernels (KernelSet& set)
    {
        const double fc1 = P.f1 / sr, fc2 = ff2 / sr;
        auto bh = [] (int i, int len)
        {
            return 0.35875 - 0.48829 * std::cos (2 * kPi * i / (len - 1))
                 + 0.14128 * std::cos (4 * kPi * i / (len - 1)) - 0.01168 * std::cos (6 * kPi * i / (len - 1));
        };
        // no allocation here: this runs on the audio thread (mode switch, crossover moves)
        double s1 = 0, s2 = 0;
        for (int i = 0; i < L; ++i)
        {
            const double x = i - c, w = bh (i, L);
            kh1[(size_t) i] = w * (x == 0 ? 2 * fc1 : std::sin (2 * kPi * fc1 * x) / (kPi * x));
            kh2[(size_t) i] = w * (x == 0 ? 2 * fc2 : std::sin (2 * kPi * fc2 * x) / (kPi * x));
            s1 += kh1[(size_t) i]; s2 += kh2[(size_t) i];
        }
        const auto& hil = hilSpec;
        auto& tmp = tmpK;
        const double sc = 1.0 / N;   // folds the ifft normalisation into the kernels
        for (int b = 0; b < 3; ++b)
        {
            auto band = [&] (int i)
            {
                const double a = kh1[(size_t) i] / s1, bb = kh2[(size_t) i] / s2;
                return b == 0 ? a : b == 1 ? bb - a : (i == c ? 1.0 : 0.0) - bb;
            };
            auto& kp = set.K[b];
            std::fill (kp.begin(), kp.end(), cd (0));
            for (int i = 0; i < L; ++i) kp[(size_t) (i + ch)] = band (i) * sc;   // delayed by ch to align with the rotated version
            fftN.run (kp.data(), false);

            std::fill (tmp.begin(), tmp.end(), cd (0));
            for (int i = 0; i < L; ++i) tmp[(size_t) i] = band (i) * sc;
            fftN.run (tmp.data(), false);
            for (int i = 0; i < N; ++i) set.K[3 + b][(size_t) i] = tmp[(size_t) i] * hil[(size_t) i];
        }
        set.f1 = P.f1; set.f2 = ff2;
    }

    // spectrum of the Hilbert FIR (independent of the crossovers: computed once per sample rate)
    void designHilbert()
    {
        hilSpec.assign ((size_t) N, 0.0);
        for (int i = 0; i < Lh; ++i)
        {
            const int x = i - ch;
            const double hann = 0.5 - 0.5 * std::cos (2 * kPi * i / (Lh - 1));   // Hann: best low-frequency reach
            hilSpec[(size_t) i] = (x % 2 != 0) ? hann * 2.0 / (kPi * x) : 0.0;
        }
        fftN.run (hilSpec.data(), false);
    }

    // phantom centre never acts on the low end: steep high-pass weight (8th order) at the Low/Mid
    // crossover (120 Hz in single band), about -48 dB one octave below
    void designWeights()
    {
        const double fc = P.singleBand ? 120.0 : P.f1;
        for (int k = 0; k <= Ns / 2; ++k)
        {
            const double f = (double) k * sr / Ns;
            wLo[(size_t) k] = k == 0 ? 0 : 1 / (1 + std::pow (fc / f, 8.0));          // low-end exclusion (high-pass)
            wHi[(size_t) k] = k == 0 ? 0 : 1 / (1 + std::pow (ff2 / f, 4.0));
            wMi[(size_t) k] = std::max (0.0, wLo[(size_t) k] - wHi[(size_t) k]);
        }
    }

    void updateSet (KernelSet& set)
    {
        for (int k = 0; k < 6; ++k)
        {
            for (int i = 0; i < N; ++i) T[(size_t) i] = W[(size_t) i] * set.K[k][(size_t) i];
            fftN.run (T.data(), true);
            auto& a = set.A[k];
            int i = 0;
            for (; i < N - B; ++i) a[(size_t) i] = a[(size_t) (i + B)] + T[(size_t) i];
            for (; i < N; ++i) a[(size_t) i] = T[(size_t) i];
        }
    }

    void linearBlock()
    {
        std::fill (W.begin(), W.end(), cd (0));
        for (int i = 0; i < B; ++i) W[(size_t) i] = cd (inM[(size_t) i], inS[(size_t) i]);
        fftN.run (W.data(), false);
        updateSet (ola[cur]);
        if (warm >= 0) { updateSet (ola[warm]); if (warmBlocks < needBlocks) ++warmBlocks; }

        // crossovers moved: prepare a new kernel set in the background, then crossfade to it
        if (warm < 0 && (std::abs (P.f1 - ola[cur].f1) > 0.01 || std::abs (ff2 - ola[cur].f2) > 0.01))
        {
            warm = 1 - cur;
            designKernels (ola[warm]);
            for (auto& a : ola[warm].A) std::fill (a.begin(), a.end(), cd (0));
            warmBlocks = 0; xfPos = 0;
        }
    }

    // one STFT frame: estimate phantom centre per bin, output (gain - 1) * centre
    void phantomFrame()
    {
        for (int i = 0; i < Ns; ++i) Zs[(size_t) i] = cd (stL[(size_t) i] * win[(size_t) i], stR[(size_t) i] * win[(size_t) i]);
        fftS.run (Zs.data(), false);

        const int h2 = Ns / 2;
        for (int k = 0; k <= h2; ++k)
        {
            const cd a = Zs[(size_t) k], bconj = std::conj (Zs[(size_t) ((Ns - k) % Ns)]);
            const cd xl = (a + bconj) * 0.5;
            const cd xr = (a - bconj) / cd (0, 2);
            pLL[(size_t) k] = pLL[(size_t) k] * psa + (1 - psa) * std::norm (xl);
            pRR[(size_t) k] = pRR[(size_t) k] * psa + (1 - psa) * std::norm (xr);
            pLR[(size_t) k] = pLR[(size_t) k] * psa + (1 - psa) * std::real (xl * std::conj (xr)); // same level AND phase
            const double psi = std::clamp (2 * pLR[(size_t) k] / (pLL[(size_t) k] + pRR[(size_t) k] + 1e-24), 0.0, 1.0);
            mask[(size_t) k] = std::pow (psi, kFocus);
            midSpec[(size_t) k] = (xl + xr) * 0.5;
        }

        // transient protect: where the mid jumps well above its recent level (attacks, consonants),
        // the phantom gain only follows the sustained level, so attacks are not exaggerated.
        // Levels are compared over +-4 bins to stay insensitive to the natural bin-to-bin fluctuation.
        for (int k = 0; k <= h2; ++k)
        {
            instMM[(size_t) k] = std::norm (midSpec[(size_t) k]);
            csInst[(size_t) k + 1] = csInst[(size_t) k] + instMM[(size_t) k];
            csAvg[(size_t) k + 1] = csAvg[(size_t) k] + pMM[(size_t) k];
        }
        for (int k = 0; k <= h2; ++k)
        {
            const int a = std::max (0, k - 4), b = std::min (h2, k + 4) + 1;
            const double r = (csInst[(size_t) b] - csInst[(size_t) a]) / (csAvg[(size_t) b] - csAvg[(size_t) a] + 1e-24);
            tw[(size_t) k] = r > 1.25 ? std::pow (1.25 / r, 0.75 * kTransient) : 1.0;
            pMM[(size_t) k] = pMM[(size_t) k] * pta + (1 - pta) * instMM[(size_t) k];
        }

        const bool listen = P.monitor == 3;
        for (int k = 0; k <= h2; ++k)
        {
            const double mk = (k == 0 || k == h2) ? mask[(size_t) k]
                                                  : 0.25 * mask[(size_t) (k - 1)] + 0.5 * mask[(size_t) k] + 0.25 * mask[(size_t) (k + 1)];
            const double gain = listen ? wLo[(size_t) k]
                              : (P.singleBand ? gp[1] * wLo[(size_t) k] : wMi[(size_t) k] * gp[1] + wHi[(size_t) k] * gp[2]) * tw[(size_t) k];
            cd y = gain * mk * midSpec[(size_t) k];
            if (k == 0 || k == h2) y = cd (y.real(), 0);
            Zs[(size_t) k] = y;
            if (k > 0 && k < h2) Zs[(size_t) (Ns - k)] = std::conj (y);
        }
        fftS.run (Zs.data(), true);

        int i = 0;
        for (; i < Ns - H; ++i) acc[(size_t) i] = acc[(size_t) (i + H)] + Zs[(size_t) i].real() * win[(size_t) i] * psc;
        for (; i < Ns; ++i) acc[(size_t) i] = Zs[(size_t) i].real() * win[(size_t) i] * psc;
        for (i = 0; i < Ns - H; ++i) { stL[(size_t) i] = stL[(size_t) (i + H)]; stR[(size_t) i] = stR[(size_t) (i + H)]; }
    }

    double sr = 48000;
    int N = 8192, L = 3071, c = 1535, Lh = 3071, ch = 1535, Ns = 4096, H = 1024, B = 1026, D = 4096;
    int pos = 0, dpos = 0, hp = 0, activeMode = 0, cur = 0, warm = -1, warmBlocks = 0, needBlocks = 7, xfPos = 0, xfLen = 2052;
    int modeState = 0, modeHold = 0;
    double modeGain = 1, modeStep = 0.002;
    bool fresh = true;
    double wf1 = -1, wf2 = -1, zf1 = 180, zf2 = 2500;
    bool wSingle = false;
    double ff2 = 2500, ksm = 0, kenv = 0, psc = 0, psa = 0, og = 1;
    double kgm = 0, kgs = 0, gmIn = 0, gmOut = 0, gm = 1, pta = 0;
    double kfade = 0, act = 1, cLL = 0, cRR = 0, cLR = 0, katt = 0, krel = 0, kgw = 0;
    int sw = 0;
    bool neutral = true;
    // zero latency: Niemitalo 90-degree pair. Dry + width correction through chain B, Recover injection through
    // chain A delayed by one sample -> +/-90 degrees within ~1.5 degree from 20 Hz to 20 kHz, symmetric image.
    // qz fades between the untouched dry (0, bit-identical at neutral) and the rotated path (1, as soon as a control moves).
    Allpass2 apBL[4], apBR[4];
    double zInj = 0, qz = 0, kq = 0;
    double gw[3] { 1, 1, 1 }, gr[3] { 1, 1, 1 }, gp[3] {};
    Params P;
    Globals g {};
    FFT fftN, fftS;
    ComplementaryXO xM, xS;
    Band band[3];
    KernelSet ola[2];
    std::vector<cd> W, T, Zs, midSpec, hilSpec, tmpK;
    std::vector<double> kh1, kh2, inM, inS, dlyL, dlyR, stL, stR, acc, pLL, pRR, pLR, mask, wLo, wMi, wHi, win, pMM, instMM, tw, csInst, csAvg;
};
} // namespace dmr
