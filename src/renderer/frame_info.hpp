/**
 * @file frame_info.hpp
 * @author Xein
 * @date 7 Dec 2026
 * @api VOXEL_API
 */

#pragma once

#include <glm/glm.hpp>
#include <toast/types.hpp>

namespace renderer {

struct FrameInfo {
	bool valid = false;

	glm::mat4 view {1.0F};
	glm::mat4 projection {1.0F};
	glm::mat4 view_projection {1.0F};
	glm::mat4 jittered_view_projection {1.0F};
	glm::mat4 previous_view_projection {1.0F};
	glm::vec3 camera_position {0.0F};
	f32 near_plane = 0.1F;
	f32 time = 0.0F;

	u32 render_mode = 0;
	bool capture = false;

	bool marched_lights = false;
	bool sampled_lights = false;
	u32 directional_light_count = 0;

	u32 width = 0;
	u32 height = 0;
};

}
