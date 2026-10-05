#pragma once

// RoomEngine: all the DSP maths for the room plugin.
// Pure C++17, no JUCE, so it can be tested on its own (see Tests/EngineTest.cpp).
//
// The idea in one line: playing a sound into a room N times is the same as
// convolving it once with the room's impulse response convolved with itself N times.
// So instead of running 15 reverbs in a chain, we precompute each "generation"
// of the room in the background, then the audio thread only ever runs two
// convolutions at once (the two generations either side of the Passes knob).

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace ata
{

// One impulse response. 1 or 2 channels, all the same length.
struct ImpulseResponse
{
    std::vector<std::vector<float>> channels;
    double sampleRate = 48000.0;

    int numChannels() const { return (int) channels.size(); }
    int length() const { return channels.empty() ? 0 : (int) channels[0].size(); }
    bool isEmpty() const { return length() == 0; }
};

// Number of points in the little spectrum line drawn in the interface.
constexpr int kSpectrumPoints = 160;
constexpr double kSpectrumLowHz = 40.0;
constexpr double kSpectrumHighHz = 16000.0;

// Everything the plugin needs for one room: every generation, plus a spectrum
// of each one for the display.
struct GenerationSet
{
    std::vector<ImpulseResponse> generations; // generations[0] is pass 1 (the room itself)
    std::vector<std::vector<float>> spectra;  // one per generation, in dB, loudest point = 0 dB
    std::string roomName;
};

struct BuildSettings
{
    int passes = 15;           // how many generations to build
    double maxSeconds = 6.0;   // generations are cut to this length (the "tape" is only so long)
    double speaker = 0.5;      // 0 = pure room, 1 = full small speaker + mic colouration per pass
    double smoothingOctaves = 1.0 / 6.0; // how much fine detail of the room to ignore (see RoomEngine.cpp)
    double depth = 0.4;        // how strongly each pass imprints the room: 1 = a full real pass,
                               // 0.4 = a bit under half, so resonances build over more passes
    double damping = 0.0;      // 0..1: how much top end each pass loses, like air absorption.
                               // 1 = about 6 dB per pass at 8 kHz, more above.
};

// Prepare a raw IR for use: keep up to 2 channels, remove DC, trim silence
// before the direct sound, and cap the length. Returns an empty IR if the input is silent.
ImpulseResponse prepareRoom (const ImpulseResponse& raw, double maxSeconds);

// Build all generations, in order. Returns false if cancelled (shouldStop
// returned true) or if the room was empty. Safe to call on any thread.
// onGenerationReady is called after each one is added to `out`, so the plugin
// can start using the early passes before the later ones are finished.
bool buildGenerations (const ImpulseResponse& room,
                       const BuildSettings& settings,
                       GenerationSet& out,
                       const std::function<bool()>& shouldStop = {},
                       const std::function<void (int index)>& onGenerationReady = {});

// A modelled placeholder room, used when no IR files are installed yet, so
// the plugin always makes a sound. Different seeds give different rooms.
ImpulseResponse makeSyntheticRoom (double sampleRate, int seed);

// Plain linear convolution of two signals (FFT based). Exposed for testing.
std::vector<float> convolve (const std::vector<float>& a, const std::vector<float>& b);

// Magnitude spectrum of an IR, sampled at kSpectrumPoints log-spaced points
// between kSpectrumLowHz and kSpectrumHighHz, in dB with the peak at 0 dB.
std::vector<float> spectrumOf (const ImpulseResponse& ir);

} // namespace ata
