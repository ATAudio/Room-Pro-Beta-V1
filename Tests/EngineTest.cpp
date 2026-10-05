// Stand-alone test for RoomEngine. No JUCE needed.
// Build and run:  c++ -std=c++17 -O2 -ISource Source/RoomEngine.cpp Tests/EngineTest.cpp -o enginetest && ./enginetest

#include "../Source/RoomEngine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

static int failures = 0;

static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

// How "tonal" a spectrum is: the gap between its loudest point and its average.
// A flat room gives a small number; a room that has turned into a few pitches gives a big one.
static double peakiness (const std::vector<float>& spectrumDb)
{
    double sum = 0.0;
    for (float v : spectrumDb) sum += v;
    return 0.0 - sum / spectrumDb.size();
}

int main()
{
    // 1. FFT convolution matches the slow textbook version.
    {
        std::mt19937 rng (1);
        std::uniform_real_distribution<float> d (-1.0f, 1.0f);
        std::vector<float> a (300), b (77);
        for (auto& v : a) v = d (rng);
        for (auto& v : b) v = d (rng);

        auto fast = ata::convolve (a, b);
        double maxErr = 0.0;
        for (size_t n = 0; n < a.size() + b.size() - 1; ++n)
        {
            double s = 0.0;
            for (size_t k = 0; k < b.size(); ++k)
                if (n >= k && n - k < a.size())
                    s += (double) a[n - k] * b[k];
            maxErr = std::max (maxErr, std::abs (s - fast[n]));
        }
        check (fast.size() == a.size() + b.size() - 1, "convolution length");
        check (maxErr < 1.0e-4, "convolution matches direct method");
    }

    // 2. A room with its silence at the start trimmed.
    {
        ata::ImpulseResponse raw;
        raw.sampleRate = 48000.0;
        raw.channels.assign (1, std::vector<float> (48000, 0.0f));
        raw.channels[0][4800] = 1.0f; // direct sound 100 ms in
        for (int i = 4801; i < 30000; ++i)
            raw.channels[0][(size_t) i] = 0.3f * std::exp (-(i - 4800) / 4000.0f) * ((i % 7) - 3) / 3.0f;

        auto room = ata::prepareRoom (raw, 6.0);
        check (! room.isEmpty(), "prepared room not empty");
        check (room.length() < 30000 - 4700, "pre-delay silence trimmed");
    }

    // 3. Build 15 generations from each synthetic room.
    for (int seed = 0; seed < 5; ++seed)
    {
        auto room = ata::makeSyntheticRoom (48000.0, seed);
        ata::BuildSettings settings;
        settings.passes = 15;

        ata::GenerationSet set;
        auto t0 = std::chrono::steady_clock::now();
        const bool ok = ata::buildGenerations (room, settings, set);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now() - t0).count();

        char label[160];
        std::snprintf (label, sizeof (label), "room %d: built 15 generations in %lld ms (room %.2f s long)",
                       seed, (long long) ms, room.length() / room.sampleRate);
        check (ok && set.generations.size() == 15 && set.spectra.size() == 15, label);

        bool finite = true, lengthOk = true, energyOk = true;
        for (auto& g : set.generations)
        {
            double e = 0.0;
            for (auto& ch : g.channels)
                for (float s : ch)
                {
                    if (! std::isfinite (s)) finite = false;
                    e += (double) s * s;
                }
            e /= g.numChannels();
            if (std::abs (e - 1.0) > 0.01) energyOk = false;
            if (g.length() > (int) (6.0 * 48000.0) + 1) lengthOk = false;
        }
        check (finite, "  all samples are real numbers");
        check (energyOk, "  every generation normalised to the same loudness");
        check (lengthOk, "  no generation longer than 6 seconds");

        const double p1 = peakiness (set.spectra.front());
        const double p15 = peakiness (set.spectra.back());
        std::snprintf (label, sizeof (label), "  pass 15 more tonal than pass 1 (%.1f dB vs %.1f dB)", p15, p1);
        check (p15 > p1 + 3.0, label);
    }

    // 4. Cancelling stops the build early.
    {
        auto room = ata::makeSyntheticRoom (48000.0, 3);
        ata::BuildSettings settings;
        settings.passes = 40;
        ata::GenerationSet set;
        int calls = 0;
        const bool ok = ata::buildGenerations (room, settings, set, [&] { return ++calls > 3; });
        check (! ok && set.generations.size() < 40, "cancel stops the build");
    }

    // 5. Damping takes top end away, pass after pass.
    {
        auto room = ata::makeSyntheticRoom (48000.0, 2);
        auto topBand = [] (const std::vector<float>& s)
        {
            // Average level of the points above about 6 kHz, relative to the loudest point.
            double sum = 0.0; int count = 0;
            for (int p = 0; p < ata::kSpectrumPoints; ++p)
            {
                const double hz = ata::kSpectrumLowHz * std::exp (std::log (ata::kSpectrumHighHz / ata::kSpectrumLowHz) * p / (ata::kSpectrumPoints - 1));
                if (hz > 6000.0) { sum += s[(size_t) p]; ++count; }
            }
            return sum / std::max (1, count);
        };

        ata::BuildSettings plain, damped;
        plain.passes = damped.passes = 8;
        damped.damping = 1.0;
        ata::GenerationSet a, b;
        ata::buildGenerations (room, plain, a);
        ata::buildGenerations (room, damped, b);
        const double ta = topBand (a.spectra.back()), tb = topBand (b.spectra.back());
        char label[160];
        std::snprintf (label, sizeof (label), "damping darkens pass 8 (top end %.1f dB vs %.1f dB)", tb, ta);
        check (tb < ta - 6.0, label);
    }

    // 6. Sharper Focus makes the room turn to tones sooner.
    {
        auto room = ata::makeSyntheticRoom (48000.0, 1);
        ata::BuildSettings soft, sharp;
        soft.passes = sharp.passes = 8;
        soft.smoothingOctaves = 0.5;
        sharp.smoothingOctaves = 1.0 / 18.0;
        ata::GenerationSet a, b;
        ata::buildGenerations (room, soft, a);
        ata::buildGenerations (room, sharp, b);
        const double pa = peakiness (a.spectra.back()), pb = peakiness (b.spectra.back());
        char label[160];
        std::snprintf (label, sizeof (label), "sharp focus more tonal at pass 8 (%.1f dB vs %.1f dB)", pb, pa);
        check (pb > pa, label);
    }

    std::printf (failures == 0 ? "\nAll tests passed.\n" : "\n%d test(s) failed.\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
