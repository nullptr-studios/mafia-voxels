/**
 * @file debug_windows.hpp
 * @author Xein
 * @date 09 Dec 2026
 */

#pragma once

#include <toast/types.hpp>

namespace renderer {

using DebugWindowFn = void (*)(void* imgui_context);

using DebugWindowHandle = u64;

VOXEL_API auto addDebugWindow(DebugWindowFn draw) -> DebugWindowHandle;
VOXEL_API void removeDebugWindow(DebugWindowHandle handle);

void drawDebugWindows(void* imgui_context);

}
