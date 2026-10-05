# Room (working title)

Amberleg Technology Audio. An audio effect based on Alvin Lucier's *I Am Sitting in a Room*:
sound goes through a room, then through the room again, and each pass brings out
the room's resonances until they are all that's left.

Two editions from one codebase:

| | Lite | Pro |
|---|---|---|
| Version | 2 | 1 |
| Rooms | 5 | 12 |
| Passes | up to 15 | up to 40 |
| Controls | On/off, Presets, Room, Passes, Speaker, Low cut, High cut, Ducking, Mix, Output | + Depth, Length, Focus, Damping, Tilt, Pre-delay, Width |

Requires macOS 10.13 or later.

## How it works

- `Source/RoomEngine.*` is all the maths, pure C++ with no JUCE. Passing sound through a room
  N times is the same as one convolution with the room convolved with itself N times, so every
  pass is worked out in advance. Test it with `Tests/EngineTest.cpp`.
- `Source/GenerationBuilder.*` works the passes out on a background thread and hands them over
  one at a time, so early passes play while later ones are still being built.
- `Source/PluginProcessor.*` runs two convolution engines, one holding an odd pass and one an
  even pass, and crossfades between them (`Source/PassPlan.h`). That's why Passes can be automated smoothly.
- `Source/PluginEditor.*` is the interface: dark navy panel, off-white condensed type,
  cream knobs, a rotary room switch, a tape counter and a chart-recorder trace.
- `Source/Presets.h` holds the factory presets.
- `Source/Edition.h` holds everything that differs between Lite and Pro.
- `Resources/Fonts/` is where the interface font goes (see the README there).

## IDs (never change these after release)

| | Lite | Pro |
|---|---|---|
| Manufacturer code | `AmbA` | `AmbA` |
| Plugin code | `RmLt` | `RmPr` |
| Bundle ID | `com.amberlegtechnology.audio.room.lite` | `com.amberlegtechnology.audio.room.pro` |

## Building

GitHub Actions builds both editions on a Mac on every push (`.github/workflows/build.yml`),
runs the engine test and validates both Audio Units with auval.
Download them from the Artifacts section of the finished run: `Room-Lite-v2` and `Room-Pro-v1`.

Parameter IDs are saved in people's sessions and must never be renamed. Parameters
added in Lite v2 / Pro v1 use version 2 in their `ParameterID`; anything added later
should use 3, and so on.
