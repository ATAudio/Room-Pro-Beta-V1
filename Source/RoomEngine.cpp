#include "RoomEngine.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <memory>
#include <random>

namespace ata
{
namespace
{
using cd = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

int nextPow2 (int n)
{
    int p = 1;
    while (p < n)
        p <<= 1;
    return p;
}

// Standard in-place iterative radix-2 FFT. inverse = true does the inverse
// transform, including the 1/N scaling.
void fft (std::vector<cd>& a, bool inverse)
{
    const int n = (int) a.size();

    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[(size_t) i], a[(size_t) j]);
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * kPi / len * (inverse ? 1.0 : -1.0);
        const cd wlen (std::cos (ang), std::sin (ang));
        const int half = len / 2;

        for (int i = 0; i < n; i += len)
        {
            cd w (1.0, 0.0);
            for (int j = 0; j < half; ++j)
            {
                const cd u = a[(size_t) (i + j)];
                const cd v = a[(size_t) (i + j + half)] * w;
                a[(size_t) (i + j)] = u + v;
                a[(size_t) (i + j + half)] = u - v;
                w *= wlen;
            }
        }
    }

    if (inverse)
    {
        const double scale = 1.0 / n;
        for (auto& x : a)
            x *= scale;
    }
}

// Magnitude response of a small speaker and microphone: a 2nd order
// high pass at 110 Hz and a 2nd order low pass at 7 kHz. Each pass through
// the air also loses a little top end, which is what makes later generations
// darker and more tonal, like the original recording.
double speakerMagnitude (double hz)
{
    const double hp = 110.0, lp = 7000.0;
    const double h = std::pow (hz / hp, 2.0);
    const double highPass = h / std::sqrt (1.0 + h * h);
    const double l = std::pow (hz / lp, 2.0);
    const double lowPass = 1.0 / std::sqrt (1.0 + l * l);
    return highPass * lowPass;
}

// Fade the last `fadeLength` samples of a channel to zero with a half cosine.
void fadeOut (std::vector<float>& x, int fadeLength)
{
    const int n = (int) x.size();
    fadeLength = std::min (fadeLength, n);
    for (int i = 0; i < fadeLength; ++i)
    {
        const double t = (double) (i + 1) / fadeLength; // 0..1 across the fade
        const double g = 0.5 * (1.0 + std::cos (kPi * t));
        x[(size_t) (n - fadeLength + i)] *= (float) g;
    }
}

// Scale so the average energy per channel is 1. For white noise this means
// the output is as loud as the input, whatever the pass.
void normaliseEnergy (ImpulseResponse& ir)
{
    double energy = 0.0;
    for (auto& ch : ir.channels)
        for (float s : ch)
            energy += (double) s * s;

    energy /= std::max (1, ir.numChannels());
    if (energy <= 1.0e-20)
        return;

    const float g = (float) (1.0 / std::sqrt (energy));
    for (auto& ch : ir.channels)
        for (auto& s : ch)
            s *= g;
}

// Precomputed twiddle factors make the FFT a lot faster than recomputing them.
struct FftPlan
{
    int n = 0;
    std::vector<cd> twiddle; // e^{-2 pi i k / n}, k < n/2
    explicit FftPlan (int size) : n (size), twiddle ((size_t) size / 2)
    {
        for (int k = 0; k < size / 2; ++k)
            twiddle[(size_t) k] = std::polar (1.0, -2.0 * kPi * k / size);
    }
};

void fftPlanned (const FftPlan& plan, std::vector<cd>& a, bool inverse)
{
    const int n = plan.n;
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[(size_t) i], a[(size_t) j]);
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const int half = len / 2;
        const int step = n / len;
        for (int i = 0; i < n; i += len)
            for (int j = 0; j < half; ++j)
            {
                cd w = plan.twiddle[(size_t) (j * step)];
                if (inverse) w = std::conj (w);
                const cd u = a[(size_t) (i + j)];
                const cd v = a[(size_t) (i + j + half)] * w;
                a[(size_t) (i + j)] = u + v;
                a[(size_t) (i + j + half)] = u - v;
            }
    }

    if (inverse)
    {
        const double scale = 1.0 / n;
        for (auto& x : a)
            x *= scale;
    }
}

// The room's frequency response at one FFT size, ready to multiply by.
// Its fine detail is smoothed over a fraction of an octave, keeping the phase.
// Without this, the tiny random ripples in a measured room (differences of a
// few dB between neighbouring frequencies) get multiplied up so fast that
// everything collapses to a single sine wave within four or five passes.
// Smoothing keeps the broad resonances of the room, which is what the ear
// hears in Lucier's piece, and lets them take over gradually.
std::vector<cd> roomResponse (const FftPlan& plan,
                              const std::vector<float>& room,
                              double sampleRate,
                              double speaker,
                              double smoothingOctaves,
                              double depth,
                              double damping)
{
    const int n = plan.n;
    std::vector<cd> b ((size_t) n);
    for (size_t i = 0; i < room.size(); ++i)
        b[i] = room[i];
    fftPlanned (plan, b, false);

    const int half = n / 2;
    std::vector<double> prefix ((size_t) half + 2, 0.0);
    for (int k = 0; k <= half; ++k)
        prefix[(size_t) k + 1] = prefix[(size_t) k] + std::norm (b[(size_t) k]);

    const double spread = std::pow (2.0, smoothingOctaves * 0.5);

    for (int k = 0; k <= half; ++k)
    {
        double gain = 1.0;

        if (k > 0)
        {
            const int lo = std::max (1, (int) std::floor (k / spread));
            const int hi = std::min (half, std::max (lo, (int) std::ceil (k * spread)));
            const double smooth = (prefix[(size_t) hi + 1] - prefix[(size_t) lo]) / (hi - lo + 1);
            const double mag = std::abs (b[(size_t) k]);
            gain = std::pow (smooth, 0.5 * depth) / std::max (mag, 1.0e-12);
        }

        if (speaker > 0.0)
        {
            const double hz = (double) k * sampleRate / n;
            gain *= (1.0 - speaker) + speaker * speakerMagnitude (hz);
        }

        if (damping > 0.0)
        {
            // Air absorption: grows with the square of frequency.
            const double hz = (double) k * sampleRate / n;
            const double lossDb = std::min (60.0, damping * 6.0 * (hz / 8000.0) * (hz / 8000.0));
            gain *= std::pow (10.0, -lossDb / 20.0);
        }

        b[(size_t) k] *= gain;
        if (k > 0 && k < half)
            b[(size_t) (n - k)] = std::conj (b[(size_t) k]); // keep the result real
    }

    return b;
}

// Convolve two real channels at once with one complex FFT: channel 0 goes in
// the real part, channel 1 in the imaginary part.
void convolveStereo (const FftPlan& plan,
                     const ImpulseResponse& previous,
                     const std::vector<std::vector<cd>>& roomSpectra,
                     int keep,
                     int natural,
                     double sampleRate,
                     ImpulseResponse& out)
{
    const int n = plan.n;
    const int numCh = previous.numChannels();
    std::vector<cd> x ((size_t) n);

    for (int i = 0; i < previous.length(); ++i)
        x[(size_t) i] = cd (previous.channels[0][(size_t) i],
                            numCh > 1 ? previous.channels[1][(size_t) i] : 0.0f);

    fftPlanned (plan, x, false);

    const auto& b0 = roomSpectra[0];
    const auto& b1 = roomSpectra[numCh > 1 ? 1 : 0];

    std::vector<cd> y ((size_t) n);
    for (int k = 0; k < n; ++k)
    {
        const cd xk = x[(size_t) k];
        const cd xm = std::conj (x[(size_t) ((n - k) % n)]);
        const cd a0 = 0.5 * (xk + xm);             // spectrum of channel 0
        const cd a1 = cd (0.0, -0.5) * (xk - xm);  // spectrum of channel 1
        y[(size_t) k] = a0 * b0[(size_t) k] + cd (0.0, 1.0) * (a1 * b1[(size_t) k]);
    }

    fftPlanned (plan, y, true);

    out.channels.assign ((size_t) numCh, std::vector<float> ((size_t) keep));
    for (int i = 0; i < keep; ++i)
    {
        out.channels[0][(size_t) i] = (float) y[(size_t) i].real();
        if (numCh > 1)
            out.channels[1][(size_t) i] = (float) y[(size_t) i].imag();
    }

    const int shortFade = (int) (0.005 * sampleRate);
    for (auto& ch : out.channels)
        fadeOut (ch, keep < natural ? std::max (shortFade, keep * 15 / 100) : shortFade);
}
} // namespace

std::vector<float> convolve (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.empty() || b.empty())
        return {};

    const int natural = (int) (a.size() + b.size()) - 1;
    const int n = nextPow2 (natural);
    std::vector<cd> fa ((size_t) n), fb ((size_t) n);
    for (size_t i = 0; i < a.size(); ++i) fa[i] = a[i];
    for (size_t i = 0; i < b.size(); ++i) fb[i] = b[i];
    fft (fa, false);
    fft (fb, false);
    for (int k = 0; k < n; ++k)
        fa[(size_t) k] *= fb[(size_t) k];
    fft (fa, true);

    std::vector<float> out ((size_t) natural);
    for (int i = 0; i < natural; ++i)
        out[(size_t) i] = (float) fa[(size_t) i].real();
    return out;
}

ImpulseResponse prepareRoom (const ImpulseResponse& raw, double maxSeconds)
{
    ImpulseResponse ir;
    ir.sampleRate = raw.sampleRate > 0 ? raw.sampleRate : 48000.0;

    if (raw.isEmpty())
        return ir;

    // Mono and stereo files are used as they are. Anything with more channels
    // (for example Ambisonic B-format files) is reduced to its first channel.
    if (raw.numChannels() <= 2)
        ir.channels = raw.channels;
    else
        ir.channels = { raw.channels[0] };

    // Remove DC offset.
    for (auto& ch : ir.channels)
    {
        double mean = 0.0;
        for (float s : ch) mean += s;
        mean /= std::max<size_t> (1, ch.size());
        for (auto& s : ch) s -= (float) mean;
    }

    float peak = 0.0f;
    for (auto& ch : ir.channels)
        for (float s : ch)
            peak = std::max (peak, std::abs (s));

    if (peak <= 1.0e-9f)
        return ImpulseResponse { {}, ir.sampleRate };

    const int len = ir.length();

    // Start just before the direct sound. Otherwise the gap before it would be
    // added again on every pass and the effect would drift later and later.
    int onset = len;
    int lastLoud = 0;
    for (auto& ch : ir.channels)
    {
        for (int i = 0; i < len; ++i)
            if (std::abs (ch[(size_t) i]) > 0.05f * peak) { onset = std::min (onset, i); break; }

        // End where the tail drops below -80 dB of the peak.
        for (int i = len - 1; i >= 0; --i)
            if (std::abs (ch[(size_t) i]) > 1.0e-4f * peak) { lastLoud = std::max (lastLoud, i); break; }
    }

    const int start = std::max (0, onset - (int) (0.0005 * ir.sampleRate));
    const int maxLen = std::max (1, (int) (maxSeconds * ir.sampleRate));
    const int end = std::min (lastLoud + 1, start + maxLen);
    const bool truncated = (lastLoud + 1) > end;

    for (auto& ch : ir.channels)
    {
        ch = std::vector<float> (ch.begin() + start, ch.begin() + std::max (end, start + 1));
        const int shortFade = (int) (0.005 * ir.sampleRate);
        fadeOut (ch, truncated ? std::max (shortFade, (int) ch.size() * 15 / 100) : shortFade);
    }

    normaliseEnergy (ir);
    return ir;
}

bool buildGenerations (const ImpulseResponse& room,
                       const BuildSettings& settings,
                       GenerationSet& out,
                       const std::function<bool()>& shouldStop,
                       const std::function<void (int)>& onGenerationReady)
{
    out.generations.clear();
    out.spectra.clear();

    if (room.isEmpty() || settings.passes < 1)
        return false;

    const int maxLength = std::max (room.length(), (int) (settings.maxSeconds * room.sampleRate));
    const double speaker = std::clamp (settings.speaker, 0.0, 1.0);
    const int numCh = std::min (2, room.numChannels());

    // Room responses are cached per FFT size. Once generations reach
    // maxLength the size stops changing, so after the first few passes
    // every pass reuses the same one.
    int cachedSize = 0;
    std::unique_ptr<FftPlan> plan;
    std::vector<std::vector<cd>> roomSpectra;

    ImpulseResponse previous;
    previous.sampleRate = room.sampleRate;
    previous.channels.assign ((size_t) numCh, std::vector<float> (1, 1.0f)); // a single click

    for (int pass = 1; pass <= settings.passes; ++pass)
    {
        if (shouldStop && shouldStop())
            return false;

        const int natural = previous.length() + room.length() - 1;
        const int size = nextPow2 (natural);

        if (size != cachedSize)
        {
            plan = std::make_unique<FftPlan> (size);
            roomSpectra.clear();
            for (int c = 0; c < numCh; ++c)
                roomSpectra.push_back (roomResponse (*plan, room.channels[(size_t) c], room.sampleRate,
                                                     speaker, settings.smoothingOctaves, settings.depth,
                                                     std::clamp (settings.damping, 0.0, 1.0)));
            cachedSize = size;
        }

        ImpulseResponse next;
        next.sampleRate = room.sampleRate;
        convolveStereo (*plan, previous, roomSpectra, std::min (natural, maxLength), natural,
                        room.sampleRate, next);
        normaliseEnergy (next);

        out.generations.push_back (next);
        out.spectra.push_back (spectrumOf (next));
        previous = std::move (next);

        if (onGenerationReady)
            onGenerationReady (pass - 1);
    }

    return true;
}

std::vector<float> spectrumOf (const ImpulseResponse& ir)
{
    std::vector<float> points ((size_t) kSpectrumPoints, -60.0f);
    if (ir.isEmpty())
        return points;

    const int n = std::min (nextPow2 (ir.length()), 1 << 20);
    std::vector<double> power ((size_t) (n / 2 + 1), 0.0);

    for (auto& ch : ir.channels)
    {
        std::vector<cd> a ((size_t) n);
        const int count = std::min ((int) ch.size(), n);
        for (int i = 0; i < count; ++i)
            a[(size_t) i] = ch[(size_t) i];
        fft (a, false);
        for (int k = 0; k <= n / 2; ++k)
            power[(size_t) k] += std::norm (a[(size_t) k]);
    }

    const double binHz = ir.sampleRate / n;
    const double ratio = std::log (kSpectrumHighHz / kSpectrumLowHz);
    float top = -1000.0f;

    for (int p = 0; p < kSpectrumPoints; ++p)
    {
        const double f0 = kSpectrumLowHz * std::exp (ratio * (p - 0.5) / (kSpectrumPoints - 1));
        const double f1 = kSpectrumLowHz * std::exp (ratio * (p + 0.5) / (kSpectrumPoints - 1));
        int k0 = std::max (1, (int) std::floor (f0 / binHz));
        int k1 = std::min (n / 2, std::max (k0, (int) std::ceil (f1 / binHz)));

        double sum = 0.0;
        for (int k = k0; k <= k1; ++k)
            sum += power[(size_t) k];
        sum /= (k1 - k0 + 1);

        const float db = (float) (10.0 * std::log10 (sum + 1.0e-20));
        points[(size_t) p] = db;
        top = std::max (top, db);
    }

    for (auto& v : points)
        v = std::max (-60.0f, v - top);

    return points;
}

ImpulseResponse makeSyntheticRoom (double sampleRate, int seed)
{
    std::mt19937 rng ((unsigned) (seed * 7919 + 17));
    std::uniform_real_distribution<float> uni (-1.0f, 1.0f);
    std::uniform_real_distribution<double> range (0.0, 1.0);

    // Five characters, from small and boxy to large and long.
    const double rt60Table[] = { 0.35, 0.7, 1.1, 1.8, 2.6 };
    const double rt60 = rt60Table[(size_t) (std::abs (seed) % 5)];
    const int len = (int) (rt60 * 1.3 * sampleRate);

    // A handful of room modes that ring a little longer than the rest.
    // These are what the repeated passes will slowly bring out.
    const int numModes = 7;
    double modeHz[numModes], modeAmp[numModes], modePhase[numModes];
    for (int m = 0; m < numModes; ++m)
    {
        modeHz[m] = 90.0 * std::pow (2.0, range (rng) * 4.0); // 90 Hz to 1.4 kHz
        modeAmp[m] = 0.15 + 0.25 * range (rng);
        modePhase[m] = range (rng) * 2.0 * kPi;
    }

    ImpulseResponse ir;
    ir.sampleRate = sampleRate;
    ir.channels.assign (2, std::vector<float> ((size_t) len, 0.0f));

    for (int c = 0; c < 2; ++c)
    {
        auto& x = ir.channels[(size_t) c];
        x[0] = 1.0f; // direct sound

        // A few early reflections.
        for (int r = 0; r < 8; ++r)
        {
            const int at = (int) ((0.003 + 0.04 * range (rng)) * sampleRate);
            if (at < len)
                x[(size_t) at] += (float) (0.6 * (range (rng) - 0.3));
        }

        for (int i = 1; i < len; ++i)
        {
            const double t = i / sampleRate;
            const double env = std::exp (-6.91 * t / rt60);
            const double modeEnv = std::exp (-6.91 * t / (rt60 * 1.4));
            double s = 0.25 * uni (rng) * env;
            for (int m = 0; m < numModes; ++m)
                s += 0.02 * modeAmp[m] * modeEnv * std::sin (2.0 * kPi * modeHz[m] * t + modePhase[m] + c);
            x[(size_t) i] += (float) s;
        }
    }

    return prepareRoom (ir, 6.0);
}

} // namespace ata
