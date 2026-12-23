/**
 * @file editor_overlays.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <toast/export.hpp>
#include <toast/uid.hpp>

namespace toast {
class VoxelPiece;
}

namespace renderer {

struct EditorOverlays {
	bool surface_unit_grid = false;
	bool surface_voxel_grid = false;
	bool voxel_edges = false;
	bool volume_edges = false;
	bool projections = false;

	toast::UID cut_root;
	bool cut_active = false;
	glm::vec4 cut_plane {0.0f};

	bool tool_box_active = false;
	toast::UID tool_root;
	glm::ivec3 tool_box_min {0};
	glm::ivec3 tool_box_max {0};
	glm::vec4 tool_box_color {1.0f};
	uint8_t tool_box_kind = 0;
	toast::VoxelPiece* tool_piece = nullptr;

	bool tool_box2_active = false;
	glm::ivec3 tool_box2_min {0};
	glm::ivec3 tool_box2_max {0};
};

[[nodiscard]]
VOXEL_API auto editorOverlays() -> EditorOverlays&;

}
