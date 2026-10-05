#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Edition.h"
#include "GenerationBuilder.h"

// The audio side of the plugin.
//
// Two convolution engines run all the time. One always holds an odd pass
// (1, 3, 5...) and the other an even pass (2, 4, 6...). The Passes knob
// crossfades between them, so 4.3 is 70% of pass 4 and 30% of pass 5.
// Because neighbouring passes are always one odd and one even, when the knob
// crosses a whole number only the engine that has faded to silent needs a new
// pass loaded. That's what keeps the knob smooth enough to automate.
//
// The wet path, in order:
//   input -> (on/off fade) -> pre-delay -> odd/even rooms, crossfaded
//         -> low cut, high cut, tilt -> width -> ducking -> mixed with dry
//
// Turning the plugin off stops new sound going into the room but lets what is
// already in there ring out, while the dry sound carries on untouched.

class RoomAudioProcessor : public juce::AudioProcessor,
                           private juce::Timer
{
public:
    RoomAudioProcessor();
    ~RoomAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return edition::name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    // Factory presets appear as programs, so hosts list them too.
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // For the interface (message thread).
    juce::AudioProcessorValueTreeState params;

    const std::vector<RoomSlot>& getRooms() const { return rooms; }
    void rescanRooms();

    // The build in progress (for the status line) and the one being heard
    // (for the spectrum and the pass dots). They differ while a new set of
    // passes is being built after Speaker, Depth, Length, Focus or Damping changes.
    std::shared_ptr<const GenerationBuilder::Snapshot> getBuildingSnapshot() const { return builder.latest(); }
    std::shared_ptr<const GenerationBuilder::Snapshot> getPlayingSnapshot() const { return playing; }

    // The pass actually playing: the knob value, held back if those passes
    // aren't built yet.
    float getPlayingPasses() const { return playingPasses.load(); }

    void applyPreset (int index);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
    void timerCallback() override;
    void loadInto (juce::dsp::Convolution& engine, const ata::ImpulseResponse& ir);
    float valueOr (std::atomic<float>* p, float fallback) const { return p != nullptr ? p->load() : fallback; }

    // A high shelf at 1 kHz with the opposite half-gain overall, so Tilt pivots
    // around 1 kHz: positive is brighter, negative is darker. Coefficients are
    // plain numbers so they can change on the audio thread without allocating.
    struct Tilt
    {
        void setGainDb (double gainDb, double sampleRate);
        void reset() { for (auto& s : z) s[0] = s[1] = 0.0f; }
        float process (int channel, float x);
        bool isFlat() const { return flat; }

        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, trim = 1;
        float z[2][2] {};
        double currentDb = 1000.0;
        bool flat = true;
    };

    GenerationBuilder builder;
    std::vector<RoomSlot> rooms;
    int currentPreset = 0;

    // Message thread state.
    GenerationBuilder::Request lastRequest;
    bool hasRequested = false;
    std::shared_ptr<const GenerationBuilder::Snapshot> playing;
    std::shared_ptr<const ata::ImpulseResponse> oddLoaded, evenLoaded;

    // Shared with the audio thread.
    std::atomic<float> playingPasses { 1.0f };
    std::atomic<int> oddPass { -1 };   // pass loaded into oddEngine, -1 = none
    std::atomic<int> evenPass { -1 };

    // Audio thread.
    juce::dsp::Convolution oddEngine { juce::dsp::Convolution::NonUniform { 1024 } };
    juce::dsp::Convolution evenEngine { juce::dsp::Convolution::NonUniform { 1024 } };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> preDelay { 1 << 16 };
    juce::dsp::StateVariableTPTFilter<float> lowCut, highCut;
    Tilt tilt;
    juce::AudioBuffer<float> dryBuffer, oddBuffer, evenBuffer;
    std::vector<float> duckCurve;
    float duckEnvelope = 0.0f;

    juce::SmoothedValue<float> oddGain, evenGain, inputGain, dryGain, wetGain, outputGain,
                               clipAmount, preDelaySamples, widthAmount, duckAmount;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowCutHz, highCutHz;
    double currentSampleRate = 48000.0;

    std::atomic<float>* bypassParam = nullptr;
    std::atomic<float>* passesParam = nullptr;
    std::atomic<float>* roomParam = nullptr;
    std::atomic<float>* speakerParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* duckingParam = nullptr;
    std::atomic<float>* depthParam = nullptr;     // Pro only
    std::atomic<float>* lengthParam = nullptr;    // Pro only
    std::atomic<float>* focusParam = nullptr;     // Pro only
    std::atomic<float>* dampingParam = nullptr;   // Pro only
    std::atomic<float>* tiltParam = nullptr;      // Pro only
    std::atomic<float>* preDelayParam = nullptr;  // Pro only
    std::atomic<float>* widthParam = nullptr;     // Pro only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomAudioProcessor)
};
