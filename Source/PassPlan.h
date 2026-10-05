#pragma once

// The two small rules behind the Passes knob, kept in one place so the
// plugin and the tests use exactly the same logic.

#include <algorithm>
#include <cmath>

namespace passplan
{
struct Choice
{
    float playing = 1.0f; // the knob, held back to the passes that are built
    int odd = -1;         // pass the odd engine should hold (1, 3, 5...), -1 = none
    int even = -1;        // pass the even engine should hold (2, 4, 6...), -1 = none
};

// Which two passes to load for a knob value, given how many are built.
inline Choice choose (float knob, int ready)
{
    Choice c;
    if (ready <= 0)
        return c;

    c.playing = std::clamp (knob, 1.0f, (float) ready);
    const int lo = (int) std::floor (c.playing);
    const int hi = std::min (lo + 1, ready);

    int odd = (lo % 2 == 1) ? lo : hi;
    int even = (lo % 2 == 0) ? lo : hi;
    if (odd % 2 == 0) odd = odd - 1 >= 1 ? odd - 1 : -1;
    if (even % 2 == 1) even = even - 1 >= 2 ? even - 1 : -1;

    c.odd = odd;
    c.even = even;
    return c;
}

// How loud each engine should be. Each is heard in proportion to how close
// its pass is to the knob: at 4.3, pass 4 gets 0.7 and pass 5 gets 0.3.
inline void weights (float playing, int odd, int even, float& oddWeight, float& evenWeight)
{
    oddWeight = odd > 0 ? std::max (0.0f, 1.0f - std::abs (playing - (float) odd)) : 0.0f;
    evenWeight = even > 0 ? std::max (0.0f, 1.0f - std::abs (playing - (float) even)) : 0.0f;
    const float sum = oddWeight + evenWeight;

    if (sum > 1.0e-4f)
    {
        oddWeight /= sum;
        evenWeight /= sum;
    }
    else if (odd > 0 || even > 0)
    {
        // Neither is near the knob yet (it jumped). Use whichever is closer
        // until the right passes arrive a moment later.
        const bool oddCloser = even <= 0
                            || (odd > 0 && std::abs (playing - (float) odd) <= std::abs (playing - (float) even));
        oddWeight = oddCloser ? 1.0f : 0.0f;
        evenWeight = oddCloser ? 0.0f : 1.0f;
    }
}
} // namespace passplan
