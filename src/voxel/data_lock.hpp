/**
 * @file data_lock.hpp
 * @author Xein
 * @date 18 Sep 2026
 * @api VOXEL_API
 */

#pragma once

#include <mutex>
#include <toast/lock_profiling.hpp>
#include <toast/types.hpp>

namespace voxel {

[[nodiscard]]
VOXEL_API auto voxelDataMutex() -> TOAST_LOCKABLE_BASE(std::recursive_mutex) &;

}
