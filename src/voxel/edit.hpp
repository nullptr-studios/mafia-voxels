/**
 * @file edit.hpp
 * @author Xein
 * @date 8 Dec 2026
 */

#pragma once

#include "voxel/nodes/voxel_node.hpp"
#include "voxel/voxel_edit.hpp"

#include <glm/glm.hpp>
#include <toast/types.hpp>

#ifndef VOXEL_API
#define VOXEL_API
#endif

namespace voxel::edit {

enum class Shape : u8 {
	box,
	sphere,
	cylinder,
	line,
};

struct Brush {
	Shape shape = Shape::box;
	glm::vec3 a {0.0f};
	glm::vec3 b {0.0f};
	f32 radius = 1.0f;
};

using Snapshot = VoxelNode::Snapshot;

VOXEL_API auto fill(VoxelNode& node, const Brush& brush, int id, WriteMode mode = WriteMode::replace, int match_id = 0)
    -> Snapshot;

VOXEL_API auto carve(VoxelNode& node, const Brush& brush) -> Snapshot;

VOXEL_API auto paint(VoxelNode& node, const Brush& brush, int id) -> Snapshot;

VOXEL_API auto line(VoxelNode& node, glm::vec3 a, glm::vec3 b, f32 radius, int id, WriteMode mode = WriteMode::replace)
    -> Snapshot;

VOXEL_API auto bucket(VoxelNode& node, glm::vec3 pos, int id, u32 limit = 1u << 20) -> Snapshot;

VOXEL_API void undo(VoxelNode& node, const Snapshot& snapshot);

}
