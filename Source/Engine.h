#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

struct Params {
    float mix = 1, shift = 5, formant = 4, speed = 0, robot = 0.35f,
          air = 0.3f, sparkle = 0.3f, dbl = 0.2f, glitch = 0, gain = 0;
    int key = 0, scale = 0;   // scale: chromatic, major, minor
};

// Mono pitch tracker (YIN) + PSOLA resynthesis with independent formant shift.
class Engine {
public:
    static constexpr int N = 32768, M = N - 1;
    float note = -1; // corrected MIDI note, for the display

    void prepare(double sampleRate) {
        sr = sampleRate;
        scaleBuf = std::max(1, int(sr / 48000.0 + 0.5));
        size = N * scaleBuf; mask = size - 1;
        while (size & mask) { size = (size | mask) + 1; mask = size - 1; }
        in.assign(size, 0); ola.assign(size, 0); wet.assign(size, 0);
        dec = std::max(1, int(sr / 12000.0));
        d.assign(2048, 0);
        latency = int(sr * 0.028);
        n = 0; nextSynth = 0; aMark = 0; f0 = 0; env = lp = hp = airLp = 0;
        dw = 0; dAcc = 0; dCount = 0; held = 0; glitchLeft = 0; lfo = 0; smooth = -1; note = -1;
    }
    int getLatency() const { return latency; }

    float process(float x, const Params& p) {
        in[n & mask] = x;
        dAcc += x;
        if (++dCount == dec) { d[dw++ & 2047] = dAcc / dec; dAcc = 0; dCount = 0; }
        if ((n & 255) == 0) detect(p);

        const long long o = n - latency;
        float y = 0, dry = 0;
        if (o >= 0) {
            while (nextSynth - grainT() <= o) grain(p);
            y = ola[o & mask]; ola[o & mask] = 0;
            dry = in[o & mask];
        }
        y = effects(y, p);
        ++n;
        float g = std::pow(10.0f, p.gain / 20.0f);
        return (dry + (y - dry) * p.mix) * g;
    }

private:
    double sr = 48000, nextSynth = 0, aMark = 0;
    int size = N, mask = M, scaleBuf = 1, dec = 4, latency = 0, dCount = 0, held = 0, glitchLeft = 0, glitchLen = 1;
    long long n = 0, dw = 0, glitchStart = 0;
    float f0 = 0, target = 0, smooth = -1, env = 0, lp = 0, hp = 0, airLp = 0, dAcc = 0, lfo = 0;
    unsigned seed = 22222;
    std::vector<float> in, ola, wet, d;

    float rnd() { seed = seed * 196314165u + 907633515u; return float(seed >> 8) / 16777216.0f; }
    double grainT() const { return f0 > 0 ? sr / f0 : sr * 0.005; }

    void detect(const Params& p) {
        const double r = sr / dec;
        const int W = 300, lo = std::max(2, int(r / 1000)), hi = int(r / 90);
        if (dw < W + hi + 1) return;
        float diff[400], sum = 0; int best = -1;
        const long long s = dw - W - hi;
        diff[0] = 1;
        for (int tau = 1; tau <= hi; ++tau) {
            float acc = 0;
            for (int i = 0; i < W; ++i) {
                float e = d[(s + i) & 2047] - d[(s + i + tau) & 2047];
                acc += e * e;
            }
            sum += acc;
            diff[tau] = sum > 1e-9f ? acc * tau / sum : 1.0f;
        }
        for (int tau = lo; tau < hi; ++tau)
            if (diff[tau] < 0.18f) {
                while (tau + 1 < hi && diff[tau + 1] < diff[tau]) ++tau;
                best = tau; break;
            }
        if (best < 0) { f0 = 0; smooth = -1; note = -1; return; }
        float a = diff[best - 1], b = diff[best], c = diff[best + 1], den = a - 2 * b + c;
        float tau = best + (std::fabs(den) > 1e-9f ? 0.5f * (a - c) / den : 0.0f);
        f0 = float(r / tau);

        float midi = 69 + 12 * std::log2(f0 / 440.0f) + p.shift;
        float q = quantize(midi, p.key, p.scale);
        float ms = p.speed, coef = ms < 1 ? 1.0f : 1 - std::exp(-256.0f / float(sr) / (ms * 0.001f));
        smooth = smooth < 0 ? q : smooth + (q - smooth) * coef;
        // speed = 0 gives the hard stepped sound; higher keeps more of the natural glide
        float natural = std::min(1.0f, ms / 200.0f);
        note = smooth + (midi - q) * natural;
        target = 440.0f * std::pow(2.0f, (note - 69) / 12.0f);
    }

    static float quantize(float midi, int key, int scale) {
        static const int sets[3] = { 0xFFF, 0xAB5, 0x5AD };
        float best = midi, dist = 100;
        for (int m = int(midi) - 2; m <= int(midi) + 3; ++m)
            if (sets[scale] >> (((m - key) % 12 + 12) % 12) & 1)
                if (std::fabs(m - midi) < dist) { dist = std::fabs(m - midi); best = float(m); }
        return best;
    }

    void grain(const Params& p) {
        const bool voiced = f0 > 0;
        const double T = grainT();
        const double hop = voiced ? std::max(sr / 2000.0, sr / double(target)) : T;
        const double f = voiced ? std::pow(2.0, p.formant / 12.0) : 1.0;
        const double s = nextSynth;

        // "robot": reuse the same slice several times, like a sample-based singer
        const int hold = voiced ? int(p.robot * 4) : 0;
        if (held < hold && s - aMark < sr * 0.06) ++held;
        else {
            held = 0;
            if (!voiced || s - aMark > sr * 0.07 || aMark > s) aMark = s;
            else while (aMark + T <= s) aMark += T;
        }
        const int half = int(T);
        const float g = float(std::min(1.5, hop / T));
        for (int k = -half; k <= half; ++k) {
            long long at = (long long)(s) + k;
            if (at < n - latency) continue;
            double src = aMark + k * f;
            if (src < 0 || src >= double(n)) continue;
            long long i = (long long)src; float fr = float(src - i);
            float v = in[i & mask] * (1 - fr) + in[(i + 1) & mask] * fr;
            float w = 0.5f + 0.5f * std::cos(3.14159265f * k / float(half + 1));
            ola[at & mask] += v * w * g;
        }
        nextSynth += hop;
    }

    float effects(float y, const Params& p) {
        const float k = float(48000.0 / sr);
        // sparkle: saturated highs
        hp += (y - hp) * 0.3f * k;
        float high = y - hp;
        y += std::tanh(high * 4) * 0.25f * p.sparkle;
        // air: breath noise that follows the voice
        env += (std::fabs(y) - env) * 0.003f * k;
        float noise = rnd() * 2 - 1;
        airLp += (noise - airLp) * 0.5f * k;
        y += (noise - airLp) * env * p.air * 0.9f;

        wet[n & mask] = y;
        // glitch: short random stutters
        if (glitchLeft == 0 && (n % int(sr * 0.25)) == 0 && rnd() < p.glitch * 0.6f) {
            glitchLen = int(sr * (0.02 + 0.04 * rnd()));
            glitchStart = n - glitchLen; glitchLeft = glitchLen * 3;
        }
        float out = y;
        if (glitchLeft > 0) {
            if (glitchStart >= 0) out = wet[(glitchStart + (glitchLen * 3 - glitchLeft) % glitchLen) & mask];
            --glitchLeft;
        }
        // double: modulated short delay
        lfo += float(6.2831853 * 0.8 / sr); if (lfo > 6.2831853f) lfo -= 6.2831853f;
        double pos = n - sr * (0.018 + 0.003 * std::sin(lfo));
        if (pos > 0) {
            long long i = (long long)pos; float fr = float(pos - i);
            out += (wet[i & mask] * (1 - fr) + wet[(i + 1) & mask] * fr) * p.dbl * 0.6f;
        }
        return out;
    }
};
