/**
 * @file render_hooks.hpp
 * @author Xein
 * @date 7 Dec 2026
 * @api VOXEL_API
 */

#pragma once

#include "voxel/body_hooks.hpp"
#include "voxel/palette.hpp"
#include "voxel/voxel_volume.hpp"

#include <glm/glm.hpp>
#include <toast/types.hpp>
#include <vector>

namespace voxel {

struct FragmentVolume {
	u64 id = 0;
	const voxel::Volume* volume = nullptr;
	const voxel::Palette* palette = nullptr;
	glm::mat4 model {1.0f};
	u32 revision = 0;
	u32 slot = 0;
	BodyHandle origin = 0;
};

struct IRenderHooks {
	static constexpr std::string_view service_name = "voxel.render_hooks";

	virtual ~IRenderHooks() = default;

	virtual void fragments(std::vector<FragmentVolume>& out) = 0;

	[[nodiscard]]
	virtual auto bodyPoseDelta(BodyHandle body) -> glm::mat4 = 0;
};

}
