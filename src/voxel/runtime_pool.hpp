/**
 * @file runtime_pool.hpp
 * @author dario
 * @date 13/09/2026
 */

#pragma once

#include "brick_pool.hpp"

#include <cstdint>
#include <mutex>
#include <toast/export.hpp>
#include <toast/lock_profiling.hpp>
#include <toast/types.hpp>

namespace voxel {

[[nodiscard]]
VOXEL_API auto runtimeBrickPool() -> BrickPool&;

#if defined(TOAST_DEV_TOOLS)
[[nodiscard]]
VOXEL_API auto createdRuntimeBrickPool() -> const BrickPool*;
#endif

[[nodiscard]]
VOXEL_API auto runtimePoolMutex() -> TOAST_LOCKABLE_BASE(std::recursive_mutex) &;

}
