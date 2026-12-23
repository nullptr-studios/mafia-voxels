/**
 * @file ray_march.hpp
 * @author dario
 * @date 13/09/2026
 */

#pragma once

#include "gpu_layout.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <toast/export.hpp>
#include <toast/types.hpp>

namespace voxel {

inline constexpr u32 k_max_march_steps = 1024;

inline constexpr f32 k_march_tie_epsilon = 1e-6f;

struct RayHit {
	bool hit = false;

	f32 t = 0.0f;

	glm::ivec3 voxel {0};

	i32 axis = -1;

	u8 material = k_empty_palette_index;

	u32 steps = 0;

	u32 coarse_steps = 0;
	u32 brick_steps = 0;
	u32 sub_steps = 0;
};

[[nodiscard]]
VOXEL_API auto marchRay(
    const gpu::PackedPool& pool, const gpu::PackedScene& scene, u32 volume, glm::vec3 origin, glm::vec3 direction, f32 t_min,
    f32 t_max, u32 max_steps = k_max_march_steps
) -> RayHit;

}
