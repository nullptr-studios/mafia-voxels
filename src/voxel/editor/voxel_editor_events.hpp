/**
 * @file voxel_editor_events.hpp
 * @author Xein
 * @date 15 Dec 2026
 */

#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <toast/events/event.hpp>
#include <toast/uid.hpp>
#include <vector>

// same names as the editor had so the c# side and the events keep working
namespace event {

struct WorkspaceConvertToProceduralVoxel : Event<WorkspaceConvertToProceduralVoxel> {
	toast::UID target;
	std::string path;
};

struct ProceduralVoxelPromoted : Event<ProceduralVoxelPromoted> {
	uint64_t workspace_handle = 0;
	toast::UID prefab_uid;
	bool success = false;
	std::string error;
};

struct VoxelSetPieceBounds : Event<VoxelSetPieceBounds> {
	toast::UID target;
	glm::ivec3 min {0};
	glm::ivec3 max {0};
};

struct VoxelCreatePiece : Event<VoxelCreatePiece> {
	toast::UID parent;
	std::string type;
	toast::UID source;
	glm::ivec3 min {0};
	glm::ivec3 max {0};
	toast::UID script;
	uint32_t mode = 0;
	toast::UID model;
	uint32_t axis = 0;
};

struct VoxelExtrude : Event<VoxelExtrude> {
	toast::UID source;
	glm::ivec3 min {0};
	glm::ivec3 max {0};
	bool inward = false;
};

struct VoxelSplitPieces : Event<VoxelSplitPieces> {
	std::vector<toast::UID> targets;
	glm::vec4 plane {0.0f};
	uint32_t keep = 0;
};

struct VoxelRotatePieces : Event<VoxelRotatePieces> {
	std::vector<toast::UID> targets;
	uint32_t axis = 2;
	int32_t turns = 1;
};

struct VoxelBucketFill : Event<VoxelBucketFill> {
	toast::UID target;
	glm::ivec3 voxel {0};
	uint32_t id = 0;
	bool search = false;
	uint32_t search_axis = 0;
	int32_t search_step = 1;
};

struct VoxelCollapsePieces : Event<VoxelCollapsePieces> {
	std::vector<toast::UID> targets;
	std::string path;
};

struct VoxelBakePiece {
	toast::UID uid;
	std::string path;
};

struct VoxelBake : Event<VoxelBake> {
	toast::UID target;
	std::string path;
	bool replace = false;
	std::string base_path;
	std::vector<VoxelBakePiece> pieces;
};

struct VoxelBakeCompleted : Event<VoxelBakeCompleted> {
	std::string path;
	std::vector<std::string> unused;
};

struct SetVoxelEditorOverlays : Event<SetVoxelEditorOverlays> {
	bool unit_grid = true;
	bool voxel_grid = false;
	bool edges = true;
	bool voxel_edges = false;
	bool projections = false;
};

struct SetVoxelCutPreview : Event<SetVoxelCutPreview> {
	toast::UID root;
	bool active = false;
	glm::vec4 plane {0.0f};
};

struct SetVoxelTool : Event<SetVoxelTool> {
	uint32_t tool = 0;
	uint32_t paint_id = 1;
	toast::UID default_script;
	uint32_t default_mode = 0;
	toast::UID default_model;
};

}
