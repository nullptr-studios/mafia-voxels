/**
 * @file procedural_pool.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once

#include "brick_pool.hpp"

#include <cstdint>
#include <toast/export.hpp>
#include <toast/types.hpp>

namespace voxel {

[[nodiscard]]
VOXEL_API auto proceduralBrickPool() -> BrickPool&;

#if defined(TOAST_DEV_TOOLS)
[[nodiscard]]
VOXEL_API auto createdProceduralBrickPool() -> const BrickPool*;
#endif

}
