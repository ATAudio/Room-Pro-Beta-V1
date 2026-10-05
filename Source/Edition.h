#pragma once

// Lite and Pro are built from the same code. CMake sets ROOM_PRO to 0 or 1
// for each target, and everything that differs between them lives here.

#ifndef ROOM_PRO
 #define ROOM_PRO 0
#endif

namespace edition
{
#if ROOM_PRO
constexpr bool isPro = true;
constexpr int maxRooms = 12;    // room slots
constexpr int maxPasses = 40;   // Lucier's own recording used 32
constexpr const char* name = "Room Pro";
#else
constexpr bool isPro = false;
constexpr int maxRooms = 5;
constexpr int maxPasses = 15;
constexpr const char* name = "Room Lite";
#endif
} // namespace edition
