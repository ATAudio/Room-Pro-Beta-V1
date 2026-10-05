#pragma once

// Factory presets. Each one lists only the settings it changes; everything
// else (apart from Room and the on/off switch) goes back to its default first,
// so a preset always sounds the same however the knobs were left.
//
// Settings that only exist in Pro (depth, focus, damping...) are skipped in Lite.

#include "Edition.h"

#include <utility>
#include <vector>

namespace presets
{
struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values; // parameter ID, real value
};

inline const std::vector<Preset>& factory()
{
    static const std::vector<Preset> list {
        { "Default", {} },

        { "Subtle space", { { "passes", 1.5f }, { "speaker", 30.0f }, { "mix", 25.0f },
                            { "lowcut", 150.0f }, { "highcut", 9000.0f } } },

        { "Vocal bloom", { { "passes", 3.0f }, { "speaker", 40.0f }, { "mix", 35.0f },
                           { "lowcut", 200.0f }, { "highcut", 8000.0f }, { "ducking", 60.0f },
                           { "predelay", 30.0f } } },

        { "Guitar halo", { { "passes", 4.0f }, { "speaker", 60.0f }, { "mix", 40.0f },
                           { "lowcut", 150.0f }, { "highcut", 7000.0f }, { "ducking", 40.0f },
                           { "width", 130.0f } } },

        { "Halfway there", { { "passes", 6.0f }, { "speaker", 50.0f }, { "mix", 45.0f },
                             { "lowcut", 100.0f }, { "highcut", 12000.0f }, { "ducking", 20.0f } } },

        { "Resonant drone", { { "passes", 12.0f }, { "speaker", 60.0f }, { "mix", 100.0f },
                              { "lowcut", 80.0f }, { "highcut", 10000.0f },
                              { "focus", 65.0f }, { "damping", 15.0f } } },

        { "The full journey", { { "passes", edition::isPro ? 32.0f : (float) edition::maxPasses },
                                { "speaker", 50.0f }, { "mix", 100.0f } } },
    };
    return list;
}
} // namespace presets
