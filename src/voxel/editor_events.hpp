/**
 * @file editor_events.hpp
 * @author Xein
 * @date 7 Dec 2026
 * @api VOXEL_API
 */

#pragma once

#include <glm/glm.hpp>
#include <string>
#include <toast/events/event.hpp>
#include <toast/types.hpp>
#include <toast/uid.hpp>
#include <vector>

namespace voxel {

struct VoxelPieceLayoutData {
	toast::UID uid;
	std::string name;
	u32 kind = 0;
	glm::ivec3 min {0};
	glm::ivec3 max {0};
	glm::vec3 color {0.0f};
	std::vector<glm::vec4> planes;
	bool resizable = false;
	u32 color_id = 0;
};

struct VoxelProjectionData {
	i32 min_h = 0;
	i32 min_v = 0;
	u32 width = 0;
	u32 height = 0;
	std::vector<u8> colors;
	std::vector<i16> depths;
	std::vector<u8> edges_h;
	std::vector<u8> edges_v;
};

struct ProceduralVoxelLayout : ::event::Event<ProceduralVoxelLayout> {
	toast::UID root_uid;
	std::vector<VoxelPieceLayoutData> pieces;
	toast::UID palette_uid;
	std::vector<VoxelProjectionData> projections;
};

}
