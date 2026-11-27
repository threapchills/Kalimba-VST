// Kalimba modal engine, C++ port of ui/engine.js (v4). Header-only, no dependencies.
// Chain: exciter -> resonator (up to 8 modes per voice) <-> body (8 modes; one shared, or one per note) -> buzz -> drive -> reverb.
// Keep this file and ui/engine.js in step: tests/parity compares their output sample for sample.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace kal
{
enum ParamId
{
    pExciter, pHard, pResonator, pDecay, pMaterial, pStretch, pTink, pDrift, pBody, pFollow, pSize, pRing, pKnock, pGive, pMix,
    pBuzz, pBuzzSens, pBuzzTone, pWarp, pAir, pRestless, pBend, pDrive, pDriveType, pDriveTone, pDriveWhere,
    pRevMix, pRevSize, pRevDecay, pRevTone, pRevMod, pLetRing, pVol, pPullScale, pPitchBend, kNumParams
};

struct ParamInfo { const char* id; const char* name; double min, max, def; int kind; }; // kind: 0 float, 1 choice, 2 toggle, 3 internal

inline const std::array<ParamInfo, kNumParams>& paramTable()
{
    static const std::array<ParamInfo, kNumParams> t = {{
        { "exciter", "Exciter", 0, 4, 0, 1 },            { "hard", "Hardness", 0, 1, 0.6, 0 },
        { "resonator", "Resonator", 0, 11, 0, 1 },       { "decay", "Sustain", 0.2, 8, 2.4, 0 },
        { "material", "Overtone Damping", 0.2, 1.6, 0.6, 0 }, { "stretch", "Overtone Stretch", 0.5, 1.3, 1, 0 },
        { "tink", "Overtone Level", 0, 1, 0.5, 0 },      { "drift", "Note Drift", 0, 25, 0, 0 },
        { "body", "Body", 0, 6, 0, 1 },                  { "follow", "Tuned Body Per Note", 0, 1, 0, 2 },
        { "size", "Body Pitch", 0.5, 2, 1, 0 },          { "ring", "Body Ring", 0.2, 3, 0.6, 0 },
        { "knock", "Strike Knock", 0, 1, 0.35, 0 },      { "give", "Give", 0, 1, 0.08, 0 },
        { "mix", "Resonator To Body", 0, 1, 0.45, 0 },   { "buzz", "Buzz Amount", 0, 1, 0, 0 },
        { "buzzSens", "Buzz Eagerness", 0, 1, 0.5, 0 },  { "buzzTone", "Buzz Cap Pitch", 0.5, 2.2, 1, 0 },
        { "warp", "Overtone Law", 0.4, 1.8, 1, 0 },      { "air", "Air", 0, 1, 0, 0 },
        { "restless", "Restless Overtones", 0, 1, 0, 0 },{ "bend", "Gravity Bend", -1, 1, 0, 0 },
        { "drive", "Drive Amount", 0, 1, 0, 0 },         { "driveType", "Drive Type", 0, 2, 0, 1 },
        { "driveTone", "Drive Tone", 0, 1, 0.7, 0 },     { "driveWhere", "Drive Position", 0, 1, 0, 1 },
        { "revMix", "Reverb Mix", 0, 1, 0.18, 0 },       { "revSize", "Reverb Size", 0.3, 2, 1, 0 },
        { "revDecay", "Reverb Decay", 0.3, 30, 2.2, 0 }, { "revTone", "Reverb Tail Colour", -1, 1, 0.35, 0 },
        { "revMod", "Reverb Drift", 0, 1, 0.2, 0 },      { "letRing", "Let Notes Ring", 0, 1, 1, 2 },
        { "vol", "Volume", 0, 1, 0.7, 0 },               { "pullScale", "Tine Pull Scale", 0, 1, 1, 0 },
        { "pitchBend", "Pitch Bend", -24, 24, 0, 3 }
    }};
    return t;
}

inline const char* const* exciterNames()   { static const char* n[] = { "Thumb", "Felt mallet", "Stick", "Brush", "Bow" }; return n; }
inline const char* const* resonatorNames() { static const char* n[] = { "Tine", "Bar", "Marimba", "String", "Tube", "Membrane", "Plate", "Bell", "Phi rod", "Prime bar", "Root plate", "Mirror string" }; return n; }
inline const char* const* bodyNames()      { static const char* n[] = { "Wood box", "Gourd", "Clay pot", "Tin can", "Skin drum", "Gong", "Pipe" }; return n; }
inline const char* const* driveNames()     { static const char* n[] = { "Warm", "Fold", "Rectify" }; return n; }

class Engine
{
public:
    static constexpr int NV = 16, NM = 8, NB = 8, NZ = 5, SH = NV * NB, RN = 8;

    Engine() { for (int i = 0; i < kNumParams; ++i) P[(size_t) i] = paramTable()[(size_t) i].def; for (int i = 0; i < 128; ++i) tineSeed[(size_t) i] = (uint32_t) (i * 7919 + 1); prepare (48000.0); }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        E_REF = 2 * std::sin (kPi * 500 / sr);
        REL = std::exp (-6.9078 / (0.12 * sr)); BOW_ATK = 1 - std::exp (-1 / (0.06 * sr)); BOW_REL = 1 - std::exp (-1 / (0.09 * sr));
        rScale = sr / 48000.0;
        RB = 16384; while (RB < 3181 * 2.2 * rScale + 128) RB *= 2;
        for (auto& b : rbuf) b.assign ((size_t) RB, 0.0f);
        static const double RLEN_[RN] = { 1423, 1637, 1877, 2099, 2351, 2659, 2903, 3181 };
        for (int i = 0; i < RN; ++i) { RLEN[i] = RLEN_[i]; rCur[i] = RLEN[i] * rScale; rLp[i] = rOut[i] = rG[i] = rModv[i] = 0; }
        rIdx = 0; rT = 0; rOn = false;
        vx.fill (0); vy.fill (0); ve.fill (0); vr.fill (0); va.fill (0); ve0.fill (0); vw.fill (1);
        bx.fill (0); by.fill (0); bE.fill (0); bR.fill (0); bW.fill (0); zx.fill (0); zy.fill (0);
        for (auto& v : V) v = Voice();
        clock = 0; cPrev = 0; seed = 22222; tick = 0; volS = P[pVol]; peak = 0; oLp[0] = oLp[1] = oDc[0] = oDc[1] = 0;
        updateBody(); updateBuzz();
    }

    void setParam (int id, double val)
    {
        if (id < 0 || id >= kNumParams) return;
        if (P[(size_t) id] == val) return;
        P[(size_t) id] = val;
        if (id == pFollow) { bx.fill (0); by.fill (0); updateBody(); }
        if (id == pSize || id == pRing || id == pBody) updateBody();
        if (id == pBuzzTone) updateBuzz();
        if (id == pLetRing && val == 0) for (auto& v : V) if (v.active && ! v.held) v.damp = REL;
    }
    double getParam (int id) const { return P[(size_t) id]; }

    void setTine (int note, float amount, uint32_t s) { note &= 127; tineAmt[(size_t) note] = amount < 0 ? 0.0f : amount > 1 ? 1.0f : amount; tineSeed[(size_t) note] = s; }
    void setTineAmount (int note, float amount) { note &= 127; tineAmt[(size_t) note] = amount < 0 ? 0.0f : amount > 1 ? 1.0f : amount; }

    void reset()
    {
        vx.fill (0); vy.fill (0); bx.fill (0); by.fill (0); zx.fill (0); zy.fill (0); cPrev = 0;
        for (int i = 0; i < RN; ++i) { std::fill (rbuf[(size_t) i].begin(), rbuf[(size_t) i].end(), 0.0f); rLp[i] = 0; }
        oLp[0] = oLp[1] = oDc[0] = oDc[1] = 0;
        for (auto& v : V) { v.active = false; v.held = false; v.pulseN = 0; v.nEnv = 0; v.bow = false; }
    }

    void noteOn (int note, double vel)
    {
        Voice* vp = nullptr;
        for (auto& c : V) if (c.active && c.note == note) { vp = &c; break; }   // same note: strike the same resonator again
        if (! vp) for (auto& c : V) if (! c.active) { vp = &c; break; }
        if (! vp) { vp = &V[0]; for (auto& c : V) if (c.age < vp->age) vp = &c; }
        Voice& v = *vp;
        const int vi = (int) (vp - V.data()), i0 = vi * NM, b0 = vi * NB;
        Patch Q; mutate ((double) tineAmt[(size_t) (note & 127)] * P[pPullScale], tineSeed[(size_t) (note & 127)], Q);
        const bool again = v.active && v.note == note; const int ex = Q.exciter;
        const double keep = again ? (ex == 0 ? 0.15 : ex == 4 ? 1.0 : 0.6) : 0.0;  // a thumb stops the tine first; a mallet mostly does not
        for (int i = 0; i < NM; ++i) { vx[(size_t) (i0 + i)] *= keep; vy[(size_t) (i0 + i)] *= keep; }
        if (! again) for (int j = 0; j < NB; ++j) { bx[(size_t) (b0 + j)] = 0; by[(size_t) (b0 + j)] = 0; }

        const Resonator& T = resonators()[(size_t) std::clamp (Q.resonator, 0, 11)];
        const double f0 = 440 * std::pow (2.0, (note - 69 + P[pDrift] * hash ((uint32_t) note) / 100) / 12);
        const double t1 = Q.decay * std::pow (220 / f0, 0.4);
        double ratios[NM]; double lowest = 1e9;
        for (int i = 0; i < NM; ++i)
        {
            double r = i < T.n ? std::max (0.05, 1 + (T.r[i] - 1) * Q.stretch) : 0.0;
            if (r > 0) r = std::max (0.125, std::pow (r, Q.warp));               // the overtone law
            ratios[i] = r; if (r > 0 && f0 * r < lowest) lowest = f0 * r;
        }
        const double eLow = eOf (lowest), et1 = eOf (f0);
        v.kappa = std::min (SPRING * eLow * eLow, 0.01);
        v.drive = std::min (SPRING * et1 * et1, 0.01) * E_REF / et1;
        for (int i = 0; i < NM; ++i)
        {
            const size_t k = (size_t) (i0 + i);
            const double ratio = ratios[i], f = f0 * ratio;
            if (ratio == 0 || f > 0.45 * sr) { va[k] = 0; ve[k] = 0.1; vr[k] = 0; continue; }
            const double et = eOf (f);
            ve0[k] = ve[k] = std::sqrt (et * et - v.kappa);                      // subtract the coupling spring so the note lands on pitch
            vr[k] = rOf (i == T.main ? t1 * (1 - 0.7 * Q.air) : std::min ({ 30.0, 4 * t1, t1 * std::pow (ratio, Q.material * (2 * Q.air - 1)) }));
            vw[k] = 1;
            va[k] = i == T.main ? 1.0 : std::min (2.0, T.a[i] * Q.tink * 2 * (1 + 1.5 * Q.air));
        }
        if (P[pFollow] != 0)
        {
            const double ts = std::pow (220 / f0, 0.3); const Body& B = bodies()[(size_t) std::clamp (Q.body, 0, 6)];
            tuneBody (b0, f0 * Q.size, ts, B, Q.ring);
            v.bg = FOLLOW_GAIN * 0.034 / (B.t[0] * Q.ring * ts) * std::pow (f0 / 220, 0.2);
        }
        else v.bg = 1;

        // exciter: a force pulse, a noise burst, or sustained noise
        const double h = Q.hard, amp = std::pow (vel, 1.5);
        double width = 0, nLevel = 0, nTime = 0, cut = 20000;
        v.bow = false;
        if (ex == 0) width = std::min (0.008, std::max (0.0002, (1.15 - h) * (1.25 - 0.5 * vel) / f0));
        else if (ex == 1) width = lerp (0.006, 0.0008, h) * (1.2 - 0.4 * vel);
        else if (ex == 2) { width = lerp (0.0012, 0.00015, h) * (1.2 - 0.4 * vel); nLevel = 0.25 + 0.5 * h; nTime = 0.004; cut = lerp (2500, 12000, h); }
        else if (ex == 3) { width = 0; nLevel = 1; nTime = lerp (0.07, 0.012, h); cut = lerp (900, 9000, h); }
        else { width = 0; v.bow = true; cut = lerp (500, 9000, h); }
        if (width > 0)
        {
            v.pulseN = std::max (2, (int) std::floor (width * sr + 0.5)); v.pulsePos = 0;
            v.gain = amp / std::max (0.3, hannSpec (f0 * v.pulseN / sr));
        }
        else { v.pulseN = 0; v.pulsePos = 0; v.gain = 0; }
        v.lpC = 1 - std::exp (-2 * kPi * std::min (cut, 0.45 * sr) / sr); v.lp = again ? v.lp : 0.0;
        if (v.bow) { v.nGain = amp * 1.3 * std::sqrt (13.8 / (std::max (0.2, t1) * sr)); v.nDec = 1; if (! again) v.nEnv = 0; }
        else if (nLevel > 0) { v.nEnv = 1; v.nDec = std::exp (-3 / (nTime * sr)); v.nGain = amp * nLevel * 3 / std::sqrt (nTime * sr); }
        else { v.nEnv = 0; v.nGain = 0; v.nDec = 0; }

        const double side = (note & 1) ? 1.0 : -1.0, amt = std::min (1.0, std::abs (note - 60) / 24.0) * 0.45 + 0.1;
        const double th = (1 + side * amt) * kPi / 4;                            // notes alternate left and right, as kalimba tines do
        v.panL = std::cos (th); v.panR = std::sin (th);
        v.active = true; v.held = true; v.note = note; v.age = ++clock; v.damp = 1;
        v.main = T.main; v.ph = hash ((uint32_t) (note + 77)) * 6.283; if (! again) { v.t = 0; v.dLp = 0; v.dDc = 0; }
        // latch the per-note settings the audio loop reads
        v.rho = Q.give; v.knock = Q.knock * KNOCK_GAIN; v.bend = Q.bend; v.rest = Q.restless;
        v.tb = std::cos (Q.mix * kPi / 2); v.send = std::sin (Q.mix * kPi / 2);
        const int dT = Q.driveType;
        v.dOn = Q.drive > 0.001; v.dType = dT; v.dG = 1 + Q.drive * Q.drive * (dT == 2 ? 8 : 40); v.dWet = std::min (1.0, Q.drive * 4);
        v.dMake = (dT == 1 ? 0.75 : dT == 2 ? 0.8 : 1.0) / (1 + Q.drive * (dT == 1 ? 0.6 : 1.4));
        v.dC = 1 - std::exp (-2 * kPi * std::min (0.45 * sr, 500 * std::pow (36.0, Q.driveTone)) / sr);
    }

    void noteOff (int note)
    {
        for (auto& v : V) if (v.active && v.note == note) { v.held = false; if (P[pLetRing] == 0) v.damp = REL; }
    }

    void process (float* L, float* R, int n)
    {
        const bool follow = P[pFollow] != 0;
        const double bb = BODY_GAIN * (follow ? 1.0 : bodies()[(size_t) std::clamp ((int) P[pBody], 0, 6)].g);
        const double sens = std::pow (40.0, P[pBuzzSens]); const bool buzzOn = P[pBuzz] > 0.001;
        const int dType = (int) P[pDriveType]; const bool dBody = P[pDriveWhere] == 0, dOut = P[pDrive] > 0.001 && P[pDriveWhere] != 0;
        const double dG = 1 + P[pDrive] * P[pDrive] * (dType == 2 ? 8 : 40), dWet = std::min (1.0, P[pDrive] * 4);
        const double dMake = (dType == 1 ? 0.75 : dType == 2 ? 0.8 : 1.0) / (1 + P[pDrive] * (dType == 1 ? 0.6 : 1.4));
        const double dC = 1 - std::exp (-2 * kPi * std::min (0.45 * sr, 500 * std::pow (36.0, P[pDriveTone])) / sr), dcC = 2 * kPi * 25 / sr;
        const bool rev = P[pRevMix] > 0.001;
        if (rev && ! rOn) for (int i = 0; i < RN; ++i) { std::fill (rbuf[(size_t) i].begin(), rbuf[(size_t) i].end(), 0.0f); rLp[i] = 0; }
        rOn = rev;
        const double rTone = P[pRevTone], rC = 1 - std::exp (-2 * kPi * (rTone >= 0 ? std::min (0.45 * sr, 16000 * std::pow (0.05, rTone)) : 500.0) / sr);
        const double rShelf = rTone < 0 ? -rTone * 0.3 : 0.0;
        if (rev) for (int i = 0; i < RN; ++i) rG[i] = std::pow (10.0, -3 * rCur[i] / (std::max (0.1, P[pRevDecay]) * sr));
        const int mask = RB - 1;

        for (int s = 0; s < n; ++s)
        {
            if ((tick & 31u) == 0)                                               // control rate: bend, wander, swell, reverb drift
            {
                const double wheel = std::pow (2.0, P[pPitchBend] / 12);
                for (int vi = 0; vi < NV; ++vi)
                {
                    Voice& v = V[(size_t) vi]; if (! v.active) continue;
                    const int i0 = vi * NM; const size_t m = (size_t) (i0 + v.main);
                    const double bf = wheel * (1 + v.bend * 0.122 * std::min (1.0, std::sqrt (vx[m] * vx[m] + vy[m] * vy[m])));
                    const bool restOn = v.rest > 0.001;
                    v.t += 32 / sr;
                    for (int i = 0; i < NM; ++i)
                    {
                        const size_t k = (size_t) (i0 + i);
                        if (va[k] == 0) continue;
                        double e = ve0[k] * bf, w = 1;
                        if (restOn && i != v.main)
                        {
                            const double a = 6.283 * v.t * (0.23 + 0.17 * i) + v.ph + i * 2.1;
                            e *= 1 + v.rest * 0.025 * std::sin (a);
                            w = 1 + v.rest * 0.85 * std::sin (a * 0.63 + i);
                        }
                        ve[k] = e < 1.9 ? e : 1.9; vw[k] = w;
                    }
                }
                if (rev) { rT += 32 / sr; for (int i = 0; i < RN; ++i) rModv[i] = i < 4 ? P[pRevMod] * 14 * rScale * std::sin (6.283 * rT * (0.31 + 0.23 * i) + i) : 0.0; }
            }
            double ubS = 0;
            if (! follow) for (int j = 0; j < NB; ++j) ubS += bx[(size_t) (SH + j)];
            double force = 0, tl = 0, tr = 0, utAll = 0, ubAll = ubS, bl = 0, br = 0;
            for (int vi = 0; vi < NV; ++vi)
            {
                Voice& v = V[(size_t) vi]; if (! v.active) continue;
                const int i0 = vi * NM, b0 = vi * NB;
                double ub = ubS;
                if (follow) { ub = 0; for (int j = 0; j < NB; ++j) ub += bx[(size_t) (b0 + j)]; ubAll += ub; }
                double ut = 0; for (int i = 0; i < NM; ++i) ut += vx[(size_t) (i0 + i)];
                double exc = 0;
                if (v.pulsePos < v.pulseN) { exc = v.gain * (1 - std::cos (2 * kPi * (v.pulsePos + 0.5) / v.pulseN)) / v.pulseN; v.pulsePos++; }
                if (v.bow) { v.nEnv += ((v.held ? 1.0 : 0.0) - v.nEnv) * (v.held ? BOW_ATK : BOW_REL); if (! v.held && v.nEnv < 1e-4) { v.bow = false; v.nEnv = 0; } }
                if (v.nEnv > 1e-5) { v.lp += v.lpC * (rnd() - v.lp); exc += v.lp * v.nEnv * v.nGain; if (! v.bow) v.nEnv *= v.nDec; }
                const bool dv = dBody && v.dOn;
                const double rho = dv && v.dType == 1 ? v.rho * (1 - v.dWet) : v.rho;   // a folded drive flips sign, so the body must not push back through it
                const double F = v.kappa * (rho * ub - ut);                            // spring between resonator and body
                double o = 0;
                for (int i = 0; i < NM; ++i)
                {
                    const size_t k = (size_t) (i0 + i);
                    const double a = va[k]; if (a == 0) continue;
                    const double e = ve[k], r = vr[k] * v.damp;
                    const double y = vy[k] - e * vx[k] + F / e + exc * a;
                    const double x = vx[k] + e * y;
                    vx[k] = x * r; vy[k] = y * r; o += x * vw[k];
                }
                tl += o * v.panL * v.tb; tr += o * v.panR * v.tb; utAll += ut;
                double push = ut;
                if (dv)                                                                // distort what this note sends into the body
                {
                    double sh = shape (ut, v.dType, v.dG);
                    if (v.dType == 2) { v.dDc += dcC * (sh - v.dDc); sh -= v.dDc; }
                    v.dLp += v.dC * (sh * v.dMake - v.dLp);
                    push = ut + v.dWet * (v.dLp - ut);
                }
                const double f = v.send * (v.drive * (push - rho * ub) + exc * v.knock);
                if (follow)
                {
                    double l1 = 0, r1 = 0;
                    for (int j = 0; j < NB; ++j)
                    {
                        const size_t k = (size_t) (b0 + j);
                        if (bW[k] == 0) continue;
                        const double E = bE[k], rr = bR[k] * v.damp;
                        const double y = by[k] - E * bx[k] + f / E;
                        const double x = bx[k] + E * y;
                        bx[k] = x * rr; by[k] = y * rr;
                        l1 += y * BODY_WL[j]; r1 += y * BODY_WR[j];
                    }
                    bl += l1 * v.bg; br += r1 * v.bg;
                }
                else force += f;
            }
            if (! follow) for (int j = 0; j < NB; ++j)
            {
                const size_t k = (size_t) (SH + j);
                if (bW[k] == 0) continue;
                const double E = bE[k];
                const double y = by[k] - E * bx[k] + force / E;
                const double x = bx[k] + E * y;
                bx[k] = x * bR[k]; by[k] = y * bR[k];
                bl += y * BODY_WL[j]; br += y * BODY_WR[j];
            }
            double zl = 0, zr = 0;
            if (buzzOn)                                                                // loose cap on the board: only touches past a threshold
            {
                double c = (utAll + ubAll) * sens - 1; c = c > 0 ? std::tanh (c) : 0.0;
                const double zin = (c - cPrev) * 0.6 + c * rnd() * 0.25; cPrev = c;
                for (int k = 0; k < NZ; ++k)
                {
                    const double y = zy[(size_t) k] - zE[(size_t) k] * zx[(size_t) k] + zin;
                    const double x = zx[(size_t) k] + zE[(size_t) k] * y;
                    zx[(size_t) k] = x * zR[(size_t) k]; zy[(size_t) k] = y * zR[(size_t) k];
                    if (k & 1) zr += y; else zl += y;
                }
                const double m = (zl + zr) * 0.6; zl = (zl + m) * P[pBuzz] * BUZZ_GAIN; zr = (zr + m) * P[pBuzz] * BUZZ_GAIN;
            }
            double ml = tl + bb * bl + zl, mr = tr + bb * br + zr;
            if (dOut)
            {
                double a = shape (ml, dType, dG), b = shape (mr, dType, dG);
                if (dType == 2) { oDc[0] += dcC * (a - oDc[0]); a -= oDc[0]; oDc[1] += dcC * (b - oDc[1]); b -= oDc[1]; }
                oLp[0] += dC * (a * dMake - oLp[0]); oLp[1] += dC * (b * dMake - oLp[1]);
                ml += dWet * (oLp[0] - ml); mr += dWet * (oLp[1] - mr);
            }
            if (rev)
            {
                const double inp = (ml + mr) * 0.5; double sum = 0;
                for (int i = 0; i < RN; ++i)
                {
                    rCur[i] += (RLEN[i] * rScale * P[pRevSize] - rCur[i]) * 0.0004;     // gliding size: the tail bends as it resizes
                    const double pos = rIdx - rCur[i] - rModv[i] - 16 * rScale + RB; const double fl = std::floor (pos); const int ip = (int) fl; const double fr = pos - fl;
                    const float* buf = rbuf[(size_t) i].data();
                    const double o = buf[ip & mask] * (1 - fr) + buf[(ip + 1) & mask] * fr;
                    rOut[i] = o; sum += o;
                }
                sum *= 0.25;
                for (int i = 0; i < RN; ++i)
                {
                    double fb = rOut[i] - sum;                                           // Householder mix: lossless before the gains
                    rLp[i] += rC * (fb - rLp[i]); fb = rTone >= 0 ? rLp[i] : fb - rShelf * rLp[i];
                    rbuf[(size_t) i][(size_t) rIdx] = (float) (((i & 2) ? -inp : inp) * 0.5 + fb * rG[i] + 1e-20);
                }
                rIdx = (rIdx + 1) & mask;
                const double k = P[pRevMix] * 0.5;
                ml += k * (rOut[0] - rOut[2] + rOut[4] - rOut[6]); mr += k * (rOut[1] - rOut[3] + rOut[5] - rOut[7]);
            }
            volS += (P[pVol] - volS) * 0.001;
            const double g = volS * MASTER;
            double l = g * ml, r2 = g * mr;
            const double pk = std::max (std::abs (l), std::abs (r2)); if (pk > peak) peak = pk;
            if (! (pk < 1e6)) { reset(); l = 0; r2 = 0; }                               // NaN / runaway guard
            L[s] = (float) std::tanh (l); R[s] = (float) std::tanh (r2);
            if ((++tick & 255u) == 0)                                                   // free silent voices, flush denormals
            {
                for (int vi = 0; vi < NV; ++vi)
                {
                    Voice& v = V[(size_t) vi]; if (! v.active || v.pulsePos < v.pulseN || v.bow || v.nEnv > 1e-5) continue;
                    double en = 0;
                    for (int i = 0; i < NM; ++i) { const size_t k = (size_t) (vi * NM + i); en += vx[k] * vx[k] + vy[k] * vy[k]; }
                    if (follow) for (int j = 0; j < NB; ++j) { const size_t k = (size_t) (vi * NB + j); en += bx[k] * bx[k] + by[k] * by[k]; }
                    if (en < 1e-12) { v.active = false; for (int i = 0; i < NM; ++i) { vx[(size_t) (vi * NM + i)] = 0; vy[(size_t) (vi * NM + i)] = 0; } }
                }
                for (size_t j = 0; j < (size_t) (SH + NB); ++j) if (std::abs (bx[j]) + std::abs (by[j]) < 1e-18) { bx[j] = 0; by[j] = 0; }
                for (size_t k = 0; k < (size_t) NZ; ++k) if (std::abs (zx[k]) + std::abs (zy[k]) < 1e-18) { zx[k] = 0; zy[k] = 0; }
            }
        }
    }

    double takePeak() { const double p = peak; peak = 0; return p; }
    bool isNoteSounding (int note) const { for (auto& v : V) if (v.active && v.held && v.note == note) return true; return false; }

    // What a pulled tine has become. Public so the editor can describe it.
    struct Patch { double hard, decay, material, stretch, tink, warp, air, restless, bend, size, ring, knock, give, mix, drive, driveTone; int exciter, resonator, body, driveType; };

    void mutate (double amt, uint32_t s, Patch& out) const
    {
        static const int    key[16]   = { pHard, pDecay, pMaterial, pStretch, pTink, pWarp, pAir, pRestless, pBend, pSize, pRing, pKnock, pGive, pMix, pDrive, pDriveTone };
        static const double mn[16]    = { 0, 0.2, 0.2, 0.5, 0, 0.4, 0, 0, -1, 0.5, 0.2, 0, 0, 0, 0, 0 };
        static const double mx[16]    = { 1, 8, 1.6, 1.3, 1, 1.8, 1, 1, 1, 2, 3, 1, 1, 1, 1, 1 };
        static const double reach[16] = { 0.55, 0, 0.5, 0.3, 0.6, 0.35, 0.7, 0.7, 0.45, 0.3, 0.35, 0.5, 0.1, 0.45, 0.6, 0.45 };
        double* dst[16] = { &out.hard, &out.decay, &out.material, &out.stretch, &out.tink, &out.warp, &out.air, &out.restless, &out.bend, &out.size, &out.ring, &out.knock, &out.give, &out.mix, &out.drive, &out.driveTone };
        for (int i = 0; i < 16; ++i)
        {
            double v = P[(size_t) key[i]];
            if (amt > 0)
            {
                const double d = h32 (s, i) * 2 - 1;
                if (i == 1) v *= std::pow (2.0, d * amt * 1.6); else v += d * amt * reach[i] * (mx[i] - mn[i]);
                v = v < mn[i] ? mn[i] : v > mx[i] ? mx[i] : v;
            }
            *dst[i] = v;
        }
        static const int ckey[4] = { pExciter, pResonator, pBody, pDriveType }; static const int count[4] = { 5, 12, 7, 3 };
        int* cdst[4] = { &out.exciter, &out.resonator, &out.body, &out.driveType };
        for (int i = 0; i < 4; ++i)
        {
            int v = (int) P[(size_t) ckey[i]];
            if (amt > 0.3 + 0.6 * h32 (s, 100 + i)) v = ((int) std::floor (h32 (s, 200 + i) * count[i])) % count[i];
            *cdst[i] = v;
        }
    }

private:
    static constexpr double kPi = 3.141592653589793;
    static constexpr double SPRING = 0.02, BODY_GAIN = 6, FOLLOW_GAIN = 1, KNOCK_GAIN = 0.008, BUZZ_GAIN = 0.35, MASTER = 0.45;

    struct Resonator { int main; int n; double r[8]; double a[8]; };
    struct Body { double g; double f[8]; double t[8]; };

    static const std::array<Resonator, 12>& resonators()
    {
        static const std::array<Resonator, 12> t = {{
            { 0, 4, { 1, 6.267, 17.547, 34.386 },                        { 1, 0.5, 0.28, 0.15 } },                          // tine: clamped-free beam
            { 0, 6, { 1, 2.756, 5.404, 8.933, 13.344, 18.638 },          { 1, 0.6, 0.4, 0.28, 0.2, 0.14 } },                // free-free bar
            { 0, 4, { 1, 4, 10, 18.2 },                                  { 1, 0.45, 0.25, 0.12 } },                         // marimba bar
            { 0, 8, { 1, 2, 3, 4, 5, 6, 7, 8 },                          { 1, 0.7, 0.5, 0.4, 0.32, 0.26, 0.22, 0.18 } },    // string
            { 0, 8, { 1, 3, 5, 7, 9, 11, 13, 15 },                       { 1, 0.5, 0.33, 0.25, 0.2, 0.16, 0.14, 0.12 } },   // closed pipe
            { 0, 8, { 1, 1.593, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501 }, { 1, 0.8, 0.6, 0.5, 0.4, 0.35, 0.3, 0.25 } },   // membrane
            { 0, 8, { 1, 2.081, 3.414, 3.893, 4.996, 5.953, 6.819, 8.279 }, { 1, 0.8, 0.65, 0.55, 0.45, 0.4, 0.33, 0.28 } },// plate
            { 1, 8, { 0.5, 1, 1.2, 1.5, 2, 2.5, 3, 4 },                  { 0.6, 1, 0.7, 0.4, 0.8, 0.4, 0.35, 0.25 } },      // bell
            { 0, 8, { 1, 1.618, 2.618, 4.236, 6.854, 11.09, 17.944, 29.034 }, { 1, 0.8, 0.65, 0.5, 0.4, 0.3, 0.22, 0.16 } },// phi rod
            { 0, 8, { 1, 1.5, 2.5, 3.5, 5.5, 6.5, 8.5, 9.5 },            { 1, 0.7, 0.6, 0.5, 0.4, 0.33, 0.27, 0.22 } },     // prime bar
            { 0, 8, { 1, 1.414, 1.732, 2, 2.236, 2.449, 2.646, 2.828 },  { 1, 0.75, 0.65, 0.6, 0.5, 0.45, 0.4, 0.35 } },    // root plate
            { 0, 8, { 1, 2, 3, 4, 0.5, 0.3333, 0.25, 5 },                { 1, 0.6, 0.4, 0.3, 0.5, 0.35, 0.25, 0.2 } }       // mirror string
        }};
        return t;
    }
    static const std::array<Body, 7>& bodies()
    {
        static const std::array<Body, 7> t = {{
            { 1,    { 190, 410, 585, 790, 1120, 1480, 1990, 2750 },   { 0.10, 0.09, 0.08, 0.07, 0.06, 0.05, 0.045, 0.04 } },
            { 0.5,  { 140, 330, 520, 760, 1050, 1400, 1900, 2500 },   { 0.22, 0.14, 0.10, 0.08, 0.06, 0.05, 0.04, 0.035 } },
            { 0.55, { 110, 240, 610, 980, 1500, 2100, 2900, 3800 },   { 0.35, 0.20, 0.07, 0.06, 0.05, 0.04, 0.035, 0.03 } },
            { 2.5,  { 420, 780, 1130, 1650, 2210, 2900, 3700, 4800 }, { 0.25, 0.22, 0.20, 0.17, 0.15, 0.13, 0.12, 0.10 } },
            { 0.4,  { 160 * 1.0, 160 * 1.593, 160 * 2.136, 160 * 2.296, 160 * 2.653, 160 * 2.918, 160 * 3.156, 160 * 3.501 }, { 0.32, 0.26, 0.2, 0.18, 0.15, 0.13, 0.11, 0.1 } },
            { 0.6,  { 220 * 1.0, 220 * 2.081, 220 * 3.414, 220 * 3.893, 220 * 4.996, 220 * 5.953, 220 * 6.819, 220 * 8.279 }, { 1.6, 1.4, 1.2, 1.0, 0.9, 0.8, 0.7, 0.6 } },
            { 0.6,  { 150, 450, 750, 1050, 1350, 1650, 1950, 2250 },  { 0.22, 0.2, 0.18, 0.16, 0.14, 0.12, 0.1, 0.09 } }
        }};
        return t;
    }

    struct Voice
    {
        bool active = false, held = false, bow = false, dOn = false;
        int note = -1, pulseN = 0, pulsePos = 0, main = 0, dType = 0;
        double age = 0, kappa = 0, drive = 0, gain = 0, nEnv = 0, nDec = 0, nGain = 0, lp = 0, lpC = 1, panL = 0.7, panR = 0.7, damp = 1, bg = 1,
               t = 0, ph = 0, dLp = 0, dDc = 0, rho = 0, knock = 0, tb = 1, send = 0, bend = 0, rest = 0, dG = 1, dWet = 0, dMake = 1, dC = 1;
    };

    double rnd() { seed = seed * 1664525u + 1013904223u; return seed / 2147483648.0 - 1; }
    static double hash (uint32_t n) { uint32_t h = n * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return h / 2147483648.0 - 1; }
    static double h32 (uint32_t a, int b)
    {
        uint32_t h = ((a ^ 0x9e3779b9u) * 2654435761u) ^ ((uint32_t) (b + 0x7f4a7c15) * 2246822519u);
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        return h / 4294967296.0;
    }
    double eOf (double f) const { return 2 * std::sin (kPi * std::min (f, 0.45 * sr) / sr); }
    double rOf (double t60) const { return std::exp (-6.9078 / (std::max (0.002, t60) * sr)); }
    static double lerp (double a, double b, double t) { return a + (b - a) * t; }
    static double hannSpec (double u)
    {
        if (std::abs (u) < 1e-6) return 1;
        if (std::abs (u - 1) < 1e-3) return 0.5;
        return std::abs (std::sin (kPi * u) / (kPi * u) / (1 - u * u));
    }
    static double shape (double u, int type, double G)   // every shaper is bounded, so nothing downstream can run away
    {
        if (type == 1) return std::sin (G * u * 0.8);
        if (type == 2) return std::abs (std::tanh (G * u)) * 1.4;
        return std::tanh (G * u);
    }
    void tuneBody (int off, double base, double tScale, const Body& B, double ring)
    {
        for (int j = 0; j < NB; ++j)
        {
            const double f = base * B.f[j] / B.f[0]; const size_t k = (size_t) (off + j);
            bW[k] = f < 0.45 * sr ? 1.0 : 0.0; bE[k] = eOf (f); bR[k] = rOf (B.t[j] * ring * tScale);
        }
    }
    void updateBody() { const Body& B = bodies()[(size_t) std::clamp ((int) P[pBody], 0, 6)]; tuneBody (SH, B.f[0] * P[pSize], 1, B, P[pRing]); }
    void updateBuzz()
    {
        static const double BUZZ_R[NZ] = { 1, 1.47, 2.09, 2.83, 3.71 };
        for (int k = 0; k < NZ; ++k) { zE[(size_t) k] = eOf (1700 * P[pBuzzTone] * BUZZ_R[k]); zR[(size_t) k] = rOf (0.022 / (1 + 0.35 * k)); }
    }

    static constexpr double BODY_WL[NB] = { 1, 0.8, -0.7, 0.6, 0.5, -0.45, 0.4, 0.3 };
    static constexpr double BODY_WR[NB] = { 1, -0.7, 0.8, 0.5, -0.6, 0.45, 0.3, -0.4 };

    double sr = 48000, E_REF = 0, REL = 0, BOW_ATK = 0, BOW_REL = 0, rScale = 1;
    std::array<double, kNumParams> P {};
    std::array<double, NV * NM> vx {}, vy {}, ve {}, vr {}, va {}, ve0 {}, vw {};
    std::array<Voice, NV> V {};
    std::array<float, 128> tineAmt {};
    std::array<uint32_t, 128> tineSeed {};
    std::array<double, SH + NB> bx {}, by {}, bE {}, bR {}, bW {};
    std::array<double, NZ> zx {}, zy {}, zE {}, zR {};
    double clock = 0, cPrev = 0, volS = 0.7, peak = 0;
    uint32_t seed = 22222, tick = 0;
    int RB = 16384, rIdx = 0; bool rOn = false; double rT = 0;
    std::array<std::vector<float>, RN> rbuf;
    double RLEN[RN] {}, rCur[RN] {}, rLp[RN] {}, rOut[RN] {}, rG[RN] {}, rModv[RN] {};
    double oLp[2] {}, oDc[2] {};
};
} // namespace kal
