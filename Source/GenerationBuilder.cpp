#include "GenerationBuilder.h"

juce::File getRoomsFolder()
{
   #if JUCE_MAC
    // ~/Library/Application Support/Amberleg Technology Audio/Room/Rooms
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                    .getChildFile ("Application Support");
   #else
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #endif

    auto folder = base.getChildFile ("Amberleg Technology Audio").getChildFile ("Room").getChildFile ("Rooms");
    if (! folder.isDirectory())
        folder.createDirectory();
    return folder;
}

std::vector<RoomSlot> scanRooms (int count)
{
    std::vector<RoomSlot> slots;

    auto files = getRoomsFolder().findChildFiles (juce::File::findFiles, false,
                                                  "*.wav;*.aif;*.aiff;*.flac",
                                                  juce::File::FollowSymlinks::no);

    // Name order, so you can control the order by numbering files: "1 Stairwell.wav", "2 Chapel.wav"...
    std::sort (files.begin(), files.end(),
               [] (const juce::File& a, const juce::File& b)
               { return a.getFileName().compareNatural (b.getFileName()) < 0; });

    for (auto& f : files)
    {
        if ((int) slots.size() >= count)
            break;

        // "3 Stone Church.wav" shows as "Stone Church".
        auto name = f.getFileNameWithoutExtension().trim();
        auto rest = name.trimStart().fromFirstOccurrenceOf (" ", false, false);
        if (name.initialSectionContainingOnly ("0123456789").isNotEmpty() && rest.isNotEmpty())
            name = rest.trim();

        slots.push_back ({ name, f, 0 });
    }

    const char* modelledNames[] = { "Small room", "Wooden room", "Hall", "Stone church", "Cathedral" };
    for (int i = (int) slots.size(); i < count; ++i)
    {
        const int seed = i % 5;
        juce::String name = juce::String ("Model: ") + modelledNames[seed];
        if (i >= 5)
            name << " " << (i / 5 + 1);
        slots.push_back ({ name, {}, seed + 5 * (i / 5) });
    }

    return slots;
}

//==============================================================================
GenerationBuilder::GenerationBuilder() : juce::Thread ("Room generation builder")
{
    formats.registerBasicFormats();
    current = std::make_shared<Snapshot>();
    startThread (juce::Thread::Priority::low);
}

GenerationBuilder::~GenerationBuilder()
{
    signalThreadShouldExit();
    notify();
    stopThread (10000);
}

void GenerationBuilder::request (const Request& r)
{
    {
        std::lock_guard<std::mutex> g (lock);
        if (hasPending && pending == r)
            return;
        pending = r;
        hasPending = true;
        ++pendingSerial;
        pendingTime = juce::Time::getMillisecondCounter();
    }
    notify();
}

std::shared_ptr<const GenerationBuilder::Snapshot> GenerationBuilder::latest() const
{
    std::lock_guard<std::mutex> g (lock);
    return current;
}

void GenerationBuilder::publish (std::shared_ptr<const Snapshot> s)
{
    std::shared_ptr<const Snapshot> old;
    {
        std::lock_guard<std::mutex> g (lock);
        old = std::move (current); // released outside the lock
        current = std::move (s);
    }
}

bool GenerationBuilder::loadRoom (const RoomSlot& slot, ata::ImpulseResponse& out, juce::String& problem)
{
    if (slot.isModelled())
    {
        out = ata::makeSyntheticRoom (48000.0, slot.seed);
        return true;
    }

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (slot.file));
    if (reader == nullptr)
    {
        problem = "Couldn't read " + slot.file.getFileName();
        return false;
    }

    // Longer than 20 seconds is almost certainly not an impulse response.
    const auto maxSamples = (juce::int64) (20.0 * reader->sampleRate);
    const int length = (int) juce::jmin (reader->lengthInSamples, maxSamples);
    const int channels = (int) juce::jmin (4u, reader->numChannels);

    juce::AudioBuffer<float> buffer (channels, length);
    reader->read (&buffer, 0, length, 0, true, true);

    ata::ImpulseResponse raw;
    raw.sampleRate = reader->sampleRate;
    for (int c = 0; c < channels; ++c)
        raw.channels.emplace_back (buffer.getReadPointer (c), buffer.getReadPointer (c) + length);

    out = raw;
    return true;
}

void GenerationBuilder::run()
{
    while (! threadShouldExit())
    {
        Request r;
        int serial = 0;

        {
            std::unique_lock<std::mutex> g (lock);
            if (! hasPending)
            {
                g.unlock();
                wait (-1);
                continue;
            }

            // Wait until the settings have been still for 150 ms.
            if (juce::Time::getMillisecondCounter() - pendingTime < 150)
            {
                g.unlock();
                wait (40);
                continue;
            }

            r = pending;
            serial = pendingSerial;
            hasPending = false;
        }

        auto isStale = [this, serial]
        {
            if (threadShouldExit())
                return true;
            std::lock_guard<std::mutex> g (lock);
            return pendingSerial != serial;
        };

        auto snap = std::make_shared<Snapshot>();
        snap->serial = serial;
        snap->room = r.room;
        snap->roomName = r.room.name;
        snap->passesWanted = r.passes;

        // Read the room (or reuse the one already read).
        if (r.room != cachedSlot || r.lengthSeconds != cachedLength)
        {
            ata::ImpulseResponse raw;
            juce::String problem;
            if (! loadRoom (r.room, raw, problem))
            {
                snap->problem = problem;
                publish (snap);
                cachedSlot = {};
                continue;
            }

            cachedRoom = ata::prepareRoom (raw, r.lengthSeconds);
            cachedSlot = r.room;
            cachedLength = r.lengthSeconds;

            if (cachedRoom.isEmpty())
            {
                snap->problem = r.room.name + " is silent";
                publish (snap);
                cachedSlot = {};
                continue;
            }
        }

        publish (snap); // tells the processor a new room is on its way

        ata::BuildSettings settings;
        settings.passes = r.passes;
        settings.maxSeconds = r.lengthSeconds;
        settings.speaker = r.speaker;
        settings.depth = r.depth;
        settings.smoothingOctaves = r.focusOctaves;
        settings.damping = r.damping;

        ata::GenerationSet set;
        std::vector<std::shared_ptr<const ata::ImpulseResponse>> gens;
        std::vector<std::shared_ptr<const std::vector<float>>> spectra;

        ata::buildGenerations (cachedRoom, settings, set, isStale, [&] (int index)
        {
            gens.push_back (std::make_shared<const ata::ImpulseResponse> (set.generations[(size_t) index]));
            spectra.push_back (std::make_shared<const std::vector<float>> (set.spectra[(size_t) index]));

            // The engine keeps its own copy to build the next pass from, so
            // this one can be freed straight away.
            set.generations[(size_t) index] = {};

            auto next = std::make_shared<Snapshot> (*snap);
            next->generations = gens;
            next->spectra = spectra;
            publish (next);
        });
    }
}
