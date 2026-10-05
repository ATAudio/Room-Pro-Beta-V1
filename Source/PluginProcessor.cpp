#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PassPlan.h"
#include "Presets.h"

namespace
{
// Lite builds everything at a fixed Depth, Length, Focus and Damping. Pro has knobs for them.
constexpr float kDefaultDepth = 40.0f;     // percent
constexpr float kDefaultLength = 6.0f;     // seconds
constexpr float kDefaultFocus = 50.0f;     // percent
constexpr float kDefaultDamping = 0.0f;    // percent
constexpr float kMaxPreDelayMs = 250.0f;

// Focus 0..100% sets how much of the room's fine detail each pass ignores:
// 0% smooths over half an octave (slow, gentle), 50% a sixth of an octave
// (Lite's fixed setting), 100% an eighteenth (fast, sharp, very tonal).
double focusToOctaves (double focus01)
{
    return (1.0 / 6.0) * std::pow (9.0, 0.5 - focus01);
}

juce::String hzText (float hz)
{
    return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz"
                         : juce::String (juce::roundToInt (hz)) + " Hz";
}
} // namespace

//==============================================================================
void RoomAudioProcessor::Tilt::setGainDb (double gainDb, double sampleRate)
{
    if (std::abs (gainDb - currentDb) < 0.01)
        return;

    const bool wasFlat = flat;
    currentDb = gainDb;
    flat = std::abs (gainDb) < 0.01;
    if (flat)
        return;
    if (wasFlat)
        reset();

    // RBJ high shelf, slope 1, at 1 kHz.
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = juce::MathConstants<double>::twoPi * 1000.0 / sampleRate;
    const double cs = std::cos (w0), sn = std::sin (w0);
    const double alpha = sn / 2.0 * std::sqrt (2.0);
    const double sqA = 2.0 * std::sqrt (A) * alpha;

    const double a0 = (A + 1) - (A - 1) * cs + sqA;
    b0 = (float) (A * ((A + 1) + (A - 1) * cs + sqA) / a0);
    b1 = (float) (-2.0 * A * ((A - 1) + (A + 1) * cs) / a0);
    b2 = (float) (A * ((A + 1) + (A - 1) * cs - sqA) / a0);
    a1 = (float) (2.0 * ((A - 1) - (A + 1) * cs) / a0);
    a2 = (float) (((A + 1) - (A - 1) * cs - sqA) / a0);
    trim = (float) std::pow (10.0, -gainDb / 40.0); // half the gain back off overall
}

float RoomAudioProcessor::Tilt::process (int channel, float x)
{
    auto& s = z[channel & 1];
    const float y = b0 * x + s[0];
    s[0] = b1 * x - a1 * y + s[1];
    s[1] = b2 * x - a2 * y;
    return y * trim;
}

//==============================================================================
RoomAudioProcessor::RoomAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "PARAMS", createParameters())
{
    bypassParam = params.getRawParameterValue ("bypass");
    passesParam = params.getRawParameterValue ("passes");
    roomParam = params.getRawParameterValue ("room");
    speakerParam = params.getRawParameterValue ("speaker");
    mixParam = params.getRawParameterValue ("mix");
    outputParam = params.getRawParameterValue ("output");
    lowCutParam = params.getRawParameterValue ("lowcut");
    highCutParam = params.getRawParameterValue ("highcut");
    duckingParam = params.getRawParameterValue ("ducking");

    if constexpr (edition::isPro)
    {
        depthParam = params.getRawParameterValue ("depth");
        lengthParam = params.getRawParameterValue ("length");
        focusParam = params.getRawParameterValue ("focus");
        dampingParam = params.getRawParameterValue ("damping");
        tiltParam = params.getRawParameterValue ("tilt");
        preDelayParam = params.getRawParameterValue ("predelay");
        widthParam = params.getRawParameterValue ("width");
    }

    rooms = scanRooms (edition::maxRooms);
    startTimerHz (30);
}

RoomAudioProcessor::~RoomAudioProcessor()
{
    stopTimer();
}

juce::AudioProcessorValueTreeState::ParameterLayout RoomAudioProcessor::createParameters()
{
    // Parameter IDs are saved in people's sessions. Never rename them after release.
    // Parameters added in Lite v2 / Pro v1 carry version 2, so Audio Unit hosts
    // keep the original ones in the same place in existing sessions.
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = juce::AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; })
                       .withLabel ("%");

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bypass", 2 }, "Bypass", false));

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "room", 1 }, "Room", 1, edition::maxRooms, 1));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "passes", 1 }, "Passes",
        juce::NormalisableRange<float> (1.0f, (float) edition::maxPasses), 5.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 1); })));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "speaker", 1 }, "Speaker",
        juce::NormalisableRange<float> (0.0f, 100.0f), 50.0f, percent));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mix", 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f), 100.0f, percent));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "output", 1 }, "Output",
        juce::NormalisableRange<float> (-24.0f, 12.0f), 0.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })
            .withLabel ("dB")));

    juce::NormalisableRange<float> lowCutRange (20.0f, 1000.0f);
    lowCutRange.setSkewForCentre (150.0f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lowcut", 2 }, "Low cut", lowCutRange, 20.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return v < 21.0f ? juce::String ("Off") : hzText (v); })
            .withLabel ("Hz")));

    juce::NormalisableRange<float> highCutRange (1000.0f, 20000.0f);
    highCutRange.setSkewForCentre (5000.0f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "highcut", 2 }, "High cut", highCutRange, 20000.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return v > 19900.0f ? juce::String ("Off") : hzText (v); })
            .withLabel ("Hz")));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ducking", 2 }, "Ducking",
        juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, percent));

    if constexpr (edition::isPro)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "depth", 1 }, "Depth",
            juce::NormalisableRange<float> (10.0f, 100.0f), kDefaultDepth, percent));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "length", 1 }, "Length",
            juce::NormalisableRange<float> (1.0f, 12.0f), kDefaultLength,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " s"; })
                .withLabel ("s")));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "focus", 2 }, "Focus",
            juce::NormalisableRange<float> (0.0f, 100.0f), kDefaultFocus, percent));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "damping", 2 }, "Damping",
            juce::NormalisableRange<float> (0.0f, 100.0f), kDefaultDamping, percent));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "tilt", 2 }, "Tilt",
            juce::NormalisableRange<float> (-6.0f, 6.0f), 0.0f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; })
                .withLabel ("dB")));

        juce::NormalisableRange<float> preDelayRange (0.0f, kMaxPreDelayMs);
        preDelayRange.setSkewForCentre (50.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "predelay", 2 }, "Pre-delay", preDelayRange, 0.0f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; })
                .withLabel ("ms")));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "width", 2 }, "Width",
            juce::NormalisableRange<float> (0.0f, 200.0f), 100.0f, percent));
    }

    return layout;
}

void RoomAudioProcessor::rescanRooms()
{
    rooms = scanRooms (edition::maxRooms);
    timerCallback();
}

double RoomAudioProcessor::getTailLengthSeconds() const
{
    return valueOr (lengthParam, kDefaultLength) + (preDelayParam != nullptr ? kMaxPreDelayMs / 1000.0 : 0.0);
}

juce::AudioProcessorParameter* RoomAudioProcessor::getBypassParameter() const
{
    // Hosts' own bypass buttons use the same switch, so the room rings out there too.
    return params.getParameter ("bypass");
}

//==============================================================================
int RoomAudioProcessor::getNumPrograms()
{
    return (int) presets::factory().size();
}

const juce::String RoomAudioProcessor::getProgramName (int index)
{
    const auto& list = presets::factory();
    return juce::isPositiveAndBelow (index, (int) list.size()) ? juce::String (list[(size_t) index].name) : juce::String();
}

void RoomAudioProcessor::setCurrentProgram (int index)
{
    // Some hosts call this with the current program while loading a session.
    // Re-applying it then would wipe the session's settings, so only act on a change.
    if (index != currentPreset)
        applyPreset (index);
}

void RoomAudioProcessor::applyPreset (int index)
{
    const auto& list = presets::factory();
    if (! juce::isPositiveAndBelow (index, (int) list.size()))
        return;

    const auto& preset = list[(size_t) index];
    currentPreset = index;

    for (auto* p : getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (ranged == nullptr || ranged->getParameterID() == "room" || ranged->getParameterID() == "bypass")
            continue;

        float target = ranged->getDefaultValue();
        for (const auto& [id, value] : preset.values)
            if (ranged->getParameterID() == id)
                target = ranged->convertTo0to1 (value);

        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost (target);
        ranged->endChangeGesture();
    }

    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
}

//==============================================================================
void RoomAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    const auto channels = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, channels };

    oddEngine.prepare (spec);
    evenEngine.prepare (spec);

    preDelay.setMaximumDelayInSamples ((int) (kMaxPreDelayMs / 1000.0 * sampleRate) + 2);
    preDelay.prepare (spec);

    lowCut.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    highCut.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    lowCut.prepare (spec);
    highCut.prepare (spec);
    tilt.reset();
    tilt.currentDb = 1000.0; // forces new coefficients for this sample rate
    tilt.flat = true;

    for (auto* b : { &dryBuffer, &oddBuffer, &evenBuffer })
        b->setSize ((int) channels, samplesPerBlock);
    duckCurve.assign ((size_t) samplesPerBlock, 1.0f);
    duckEnvelope = 0.0f;

    for (auto* s : { &oddGain, &evenGain, &inputGain, &dryGain, &wetGain, &outputGain,
                     &clipAmount, &preDelaySamples, &widthAmount, &duckAmount })
        s->reset (sampleRate, 0.03);
    lowCutHz.reset (sampleRate, 0.05);
    highCutHz.reset (sampleRate, 0.05);

    const bool on = bypassParam->load() < 0.5f;
    const float mix = mixParam->load() / 100.0f;
    inputGain.setCurrentAndTargetValue (on ? 1.0f : 0.0f);
    dryGain.setCurrentAndTargetValue (on ? 1.0f - mix : 1.0f);
    wetGain.setCurrentAndTargetValue (mix);
    outputGain.setCurrentAndTargetValue (on ? juce::Decibels::decibelsToGain (outputParam->load()) : 1.0f);
    clipAmount.setCurrentAndTargetValue (on ? 1.0f : 0.0f);
    preDelaySamples.setCurrentAndTargetValue (valueOr (preDelayParam, 0.0f) * 0.001f * (float) sampleRate);
    widthAmount.setCurrentAndTargetValue (valueOr (widthParam, 100.0f) / 100.0f);
    duckAmount.setCurrentAndTargetValue (duckingParam->load() / 100.0f);

    const float nyquistLimit = 0.45f * (float) sampleRate;
    lowCutHz.setCurrentAndTargetValue (juce::jlimit (20.0f, nyquistLimit, lowCutParam->load()));
    highCutHz.setCurrentAndTargetValue (juce::jlimit (20.0f, nyquistLimit, highCutParam->load()));
    lowCut.setCutoffFrequency (lowCutHz.getCurrentValue());
    highCut.setCutoffFrequency (highCutHz.getCurrentValue());
    // The engines keep whatever pass they were last given, so nothing needs reloading here.
}

void RoomAudioProcessor::releaseResources()
{
    oddEngine.reset();
    evenEngine.reset();
    preDelay.reset();
    lowCut.reset();
    highCut.reset();
}

bool RoomAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

//==============================================================================
// Runs 30 times a second on the message thread. Keeps the builder working on
// the right room, and keeps the two engines holding the right passes.
void RoomAudioProcessor::timerCallback()
{
    if (rooms.empty())
        return;

    // 1. Ask for the right room and settings.
    GenerationBuilder::Request r;
    const int roomIndex = juce::jlimit (0, (int) rooms.size() - 1, (int) roomParam->load() - 1);
    r.room = rooms[(size_t) roomIndex];
    r.passes = edition::maxPasses;
    r.speaker = std::round (speakerParam->load()) / 100.0;
    r.depth = std::round (valueOr (depthParam, kDefaultDepth)) / 100.0;
    r.lengthSeconds = std::round (valueOr (lengthParam, kDefaultLength) * 10.0) / 10.0;
    r.focusOctaves = focusToOctaves (std::round (valueOr (focusParam, kDefaultFocus)) / 100.0);
    r.damping = std::round (valueOr (dampingParam, kDefaultDamping)) / 100.0;

    if (! hasRequested || r != lastRequest)
    {
        builder.request (r);
        lastRequest = r;
        hasRequested = true;
    }

    // 2. Decide which build to hear. A build of a different room is used as
    //    soon as its first pass is ready. A rebuild of the same room (after
    //    Speaker, Depth, Length, Focus or Damping changed) is only used once
    //    it has caught up with the Passes knob, so the sound doesn't jump
    //    back to pass 1 and climb up again.
    auto latest = builder.latest();
    const float knob = passesParam->load();

    if (playing != nullptr && latest->serial == playing->serial)
    {
        playing = latest; // same build, more passes ready
    }
    else if (latest->passesReady() > 0)
    {
        const bool haveSound = playing != nullptr && playing->passesReady() > 0;
        const bool sameRoom = haveSound && playing->room == latest->room;
        const int needed = juce::jmin (latest->passesWanted, (int) std::ceil (knob));

        if (! sameRoom || latest->passesReady() >= needed)
            playing = latest;
    }

    if (playing == nullptr || playing->passesReady() == 0)
        return; // keep playing whatever is loaded until something is ready

    // 3. Work out which passes should be loaded.
    const auto choice = passplan::choose (knob, playing->passesReady());

    // 4. Load any that changed. The engines crossfade internally when they get a new one.
    if (choice.odd > 0)
    {
        auto ir = playing->generations[(size_t) choice.odd - 1];
        if (ir != oddLoaded)
        {
            loadInto (oddEngine, *ir);
            oddLoaded = ir;
            oddPass = choice.odd;
        }
    }

    if (choice.even > 0)
    {
        auto ir = playing->generations[(size_t) choice.even - 1];
        if (ir != evenLoaded)
        {
            loadInto (evenEngine, *ir);
            evenLoaded = ir;
            evenPass = choice.even;
        }
    }

    playingPasses = choice.playing;
}

void RoomAudioProcessor::loadInto (juce::dsp::Convolution& engine, const ata::ImpulseResponse& ir)
{
    // The engine takes ownership of this buffer, so it's made here, off the audio thread.
    juce::AudioBuffer<float> buffer (ir.numChannels(), ir.length());
    for (int c = 0; c < ir.numChannels(); ++c)
        buffer.copyFrom (c, 0, ir.channels[(size_t) c].data(), ir.length());

    engine.loadImpulseResponse (std::move (buffer), ir.sampleRate,
                                ir.numChannels() > 1 ? juce::dsp::Convolution::Stereo::yes
                                                     : juce::dsp::Convolution::Stereo::no,
                                juce::dsp::Convolution::Trim::no,
                                juce::dsp::Convolution::Normalise::no);
}

//==============================================================================
void RoomAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), oddBuffer.getNumChannels());

    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, numSamples);

    if (numSamples == 0 || numChannels == 0)
        return;

    // Hosts should never send a bigger block than they promised, but some do.
    if (numSamples > oddBuffer.getNumSamples())
    {
        for (auto* b : { &dryBuffer, &oddBuffer, &evenBuffer })
            b->setSize (b->getNumChannels(), numSamples, false, false, true);
        duckCurve.resize ((size_t) numSamples, 1.0f);
    }

    const auto sr = (float) currentSampleRate;
    const bool on = bypassParam->load() < 0.5f;
    const float mix = mixParam->load() / 100.0f;

    inputGain.setTargetValue (on ? 1.0f : 0.0f);
    dryGain.setTargetValue (on ? 1.0f - mix : 1.0f);   // off: the dry sound carries on untouched...
    wetGain.setTargetValue (mix);                      // ...and the room rings out at its usual level
    outputGain.setTargetValue (on ? juce::Decibels::decibelsToGain (outputParam->load()) : 1.0f);
    clipAmount.setTargetValue (on ? 1.0f : 0.0f);
    preDelaySamples.setTargetValue (valueOr (preDelayParam, 0.0f) * 0.001f * sr);
    widthAmount.setTargetValue (valueOr (widthParam, 100.0f) / 100.0f);
    duckAmount.setTargetValue (duckingParam->load() / 100.0f);
    lowCutHz.setTargetValue (juce::jlimit (20.0f, 0.45f * sr, lowCutParam->load()));
    highCutHz.setTargetValue (juce::jlimit (20.0f, 0.45f * sr, highCutParam->load()));

    // 1. Keep the dry sound, and follow its level for ducking: the room is
    //    pulled down while you play and blooms back in the gaps.
    const float attack = 1.0f - std::exp (-1.0f / (0.010f * sr));
    const float release = 1.0f - std::exp (-1.0f / (0.250f * sr));

    for (int i = 0; i < numSamples; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < numChannels; ++c)
        {
            const float x = buffer.getSample (c, i);
            dryBuffer.setSample (c, i, x);
            peak = juce::jmax (peak, std::abs (x));
        }

        duckEnvelope += (peak > duckEnvelope ? attack : release) * (peak - duckEnvelope);
        duckCurve[(size_t) i] = 1.0f / (1.0f + 8.0f * duckAmount.getNextValue() * duckEnvelope);
    }

    // 2. What goes into the room: faded by the on/off switch, then pre-delayed.
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = inputGain.getNextValue();
        preDelay.setDelay (preDelaySamples.getNextValue());
        for (int c = 0; c < numChannels; ++c)
        {
            preDelay.pushSample (c, buffer.getSample (c, i) * g);
            const float y = preDelay.popSample (c);
            oddBuffer.setSample (c, i, y);
            evenBuffer.setSample (c, i, y);
        }
    }

    // 3. Through the room: the two passes either side of the knob.
    juce::dsp::AudioBlock<float> oddBlock (oddBuffer.getArrayOfWritePointers(), (size_t) numChannels, (size_t) numSamples);
    juce::dsp::AudioBlock<float> evenBlock (evenBuffer.getArrayOfWritePointers(), (size_t) numChannels, (size_t) numSamples);
    oddEngine.process (juce::dsp::ProcessContextReplacing<float> (oddBlock));
    evenEngine.process (juce::dsp::ProcessContextReplacing<float> (evenBlock));

    float wo = 0.0f, we = 0.0f;
    passplan::weights (playingPasses.load(), oddPass.load(), evenPass.load(), wo, we);
    oddGain.setTargetValue (wo);
    evenGain.setTargetValue (we);

    for (int i = 0; i < numSamples; ++i)
    {
        const float go = oddGain.getNextValue();
        const float ge = evenGain.getNextValue();
        for (int c = 0; c < numChannels; ++c)
            oddBuffer.setSample (c, i, oddBuffer.getSample (c, i) * go + evenBuffer.getSample (c, i) * ge);
    }

    // From here oddBuffer holds the room sound.
    // 4. Tone: low cut and high cut (12 dB per octave), then tilt.
    lowCut.setCutoffFrequency (lowCutHz.skip (numSamples));
    lowCut.process (juce::dsp::ProcessContextReplacing<float> (oddBlock));

    const float highHz = highCutHz.skip (numSamples);
    if (highHz < 19900.0f)
    {
        highCut.setCutoffFrequency (highHz);
        highCut.process (juce::dsp::ProcessContextReplacing<float> (oddBlock));
    }
    else
    {
        highCut.reset(); // "Off": leave the top end alone
    }

    tilt.setGainDb (valueOr (tiltParam, 0.0f), currentSampleRate);
    if (! tilt.isFlat())
        for (int c = 0; c < numChannels; ++c)
        {
            auto* d = oddBuffer.getWritePointer (c);
            for (int i = 0; i < numSamples; ++i)
                d[i] = tilt.process (c, d[i]);
        }

    // 5. Width: 0% = mono, 100% = as recorded, 200% = extra wide.
    if (numChannels == 2)
    {
        auto* l = oddBuffer.getWritePointer (0);
        auto* r = oddBuffer.getWritePointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            const float w = widthAmount.getNextValue();
            const float mid = 0.5f * (l[i] + r[i]);
            const float side = 0.5f * (l[i] - r[i]) * w;
            l[i] = mid + side;
            r[i] = mid - side;
        }
    }
    else
    {
        widthAmount.skip (numSamples);
    }

    // 6. Mix with the dry sound, then output level and a soft ceiling.
    //
    // Each pass is normalised so white noise comes out at the same level it
    // went in. Real music is peakier than noise and lands on resonances, so
    // it comes out louder. wetTrim roughly evens that out.
    //
    // Late passes concentrate energy into a few pitches, and a note that lands
    // on one can jump up a lot, so anything over 0.9 is rounded off so it never
    // passes 0 dBFS. When the plugin is off the ceiling fades out too, so the
    // dry sound passes through untouched.
    constexpr float wetTrim = 0.5f; // -6 dB

    for (int i = 0; i < numSamples; ++i)
    {
        const float dg = dryGain.getNextValue();
        const float wg = wetGain.getNextValue() * wetTrim * duckCurve[(size_t) i];
        const float og = outputGain.getNextValue();
        const float ca = clipAmount.getNextValue();

        for (int c = 0; c < numChannels; ++c)
        {
            float x = (dryBuffer.getSample (c, i) * dg + oddBuffer.getSample (c, i) * wg) * og;
            const float a = std::abs (x);
            if (a > 0.9f && ca > 0.0f)
            {
                const float clipped = std::copysign (0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f), x);
                x += ca * (clipped - x);
            }
            buffer.setSample (c, i, x);
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* RoomAudioProcessor::createEditor()
{
    return new RoomAudioProcessorEditor (*this);
}

void RoomAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = params.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void RoomAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (params.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentPreset = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("preset", 0));
            params.replaceState (tree);
        }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RoomAudioProcessor();
}
