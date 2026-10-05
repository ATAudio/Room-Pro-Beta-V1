#pragma once

// GenerationBuilder: a background thread that loads a room and works out
// every pass of it, so neither the audio thread nor the interface ever waits.
//
// How it is used:
//   - The processor calls request() whenever the room or a setting that
//     changes the maths (Speaker, Depth, Length, Focus, Damping) changes.
//   - The thread waits until nothing has changed for a moment (so dragging a
//     knob doesn't start fifty builds), then builds pass 1, 2, 3...
//   - After each pass it publishes a new Snapshot. The processor picks up the
//     latest one with latest(). Early passes are usable straight away.
//   - If a new request arrives mid-build, the old build is abandoned.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include "RoomEngine.h"

#include <memory>
#include <mutex>

struct RoomSlot
{
    juce::String name;
    juce::File file;       // empty for a modelled room
    int seed = 0;          // used for modelled rooms

    bool isModelled() const { return file == juce::File(); }
    bool operator== (const RoomSlot& o) const { return name == o.name && file == o.file && seed == o.seed; }
    bool operator!= (const RoomSlot& o) const { return ! (*this == o); }
};

// The folder the plugin reads room files from. Created if it doesn't exist.
juce::File getRoomsFolder();

// Read the rooms folder and fill `count` slots, in file name order.
// Empty slots are filled with modelled rooms so there is always something to hear.
std::vector<RoomSlot> scanRooms (int count);

class GenerationBuilder : private juce::Thread
{
public:
    struct Request
    {
        RoomSlot room;
        int passes = 15;
        double speaker = 0.5;
        double depth = 0.4;
        double lengthSeconds = 6.0;
        double focusOctaves = 1.0 / 6.0;   // smoothing width: smaller = sharper, more tonal
        double damping = 0.0;

        bool operator== (const Request& o) const
        {
            return room == o.room && passes == o.passes && speaker == o.speaker
                && depth == o.depth && lengthSeconds == o.lengthSeconds
                && focusOctaves == o.focusOctaves && damping == o.damping;
        }
        bool operator!= (const Request& o) const { return ! (*this == o); }
    };

    struct Snapshot
    {
        int serial = 0;                  // changes every time a new build starts
        RoomSlot room;                   // which room this build is of
        juce::String roomName;
        juce::String problem;            // set if the room file couldn't be read
        int passesWanted = 0;
        std::vector<std::shared_ptr<const ata::ImpulseResponse>> generations;
        std::vector<std::shared_ptr<const std::vector<float>>> spectra;

        int passesReady() const { return (int) generations.size(); }
        bool isComplete() const { return passesReady() >= passesWanted; }
    };

    GenerationBuilder();
    ~GenerationBuilder() override;

    // Message thread only.
    void request (const Request& r);

    // Any thread except the audio thread (it takes a short lock).
    std::shared_ptr<const Snapshot> latest() const;

private:
    void run() override;
    void publish (std::shared_ptr<const Snapshot> s);
    bool loadRoom (const RoomSlot& slot, ata::ImpulseResponse& out, juce::String& problem);

    mutable std::mutex lock;
    Request pending;
    bool hasPending = false;
    int pendingSerial = 0;
    juce::uint32 pendingTime = 0;
    std::shared_ptr<const Snapshot> current;

    // Cache of the last room read from disk, so changing Speaker doesn't re-read the file.
    RoomSlot cachedSlot;
    double cachedLength = -1.0;
    ata::ImpulseResponse cachedRoom;

    juce::AudioFormatManager formats;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GenerationBuilder)
};
