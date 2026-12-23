#include "voxel/edit.hpp"

#include <array>
#include <unordered_set>
#include <vector>

namespace voxel::edit {

auto fill(VoxelNode& node, const Brush& brush, int id, WriteMode mode, int match_id) -> Snapshot {
	Snapshot before = node.snapshot();
	switch (brush.shape) {
		case Shape::box: node.fillBox(brush.a, brush.b, id, mode, match_id); break;
		case Shape::sphere: node.fillSphere(brush.a, brush.radius, id, mode, match_id); break;
		case Shape::cylinder: node.fillCylinder(brush.a, brush.b, brush.radius, id, mode, match_id); break;
		case Shape::line: node.fillLine(brush.a, brush.b, brush.radius, id, mode, match_id); break;
	}
	return before;
}

auto carve(VoxelNode& node, const Brush& brush) -> Snapshot {
	Snapshot before = node.snapshot();
	switch (brush.shape) {
		case Shape::box: node.carveBox(brush.a, brush.b); break;
		case Shape::sphere: node.carveSphere(brush.a, brush.radius); break;
		case Shape::cylinder: node.carveCylinder(brush.a, brush.b, brush.radius); break;
		case Shape::line: node.carveLine(brush.a, brush.b, brush.radius); break;
	}
	return before;
}

auto paint(VoxelNode& node, const Brush& brush, int id) -> Snapshot {
	Snapshot before = node.snapshot();
	switch (brush.shape) {
		case Shape::box: node.paintBox(brush.a, brush.b, id); break;
		case Shape::sphere: node.paintSphere(brush.a, brush.radius, id); break;
		case Shape::cylinder:
		case Shape::line: break;
	}
	return before;
}

auto line(VoxelNode& node, glm::vec3 a, glm::vec3 b, f32 radius, int id, WriteMode mode) -> Snapshot {
	Snapshot before = node.snapshot();
	node.fillLine(a, b, radius, id, mode, 0);
	return before;
}

auto bucket(VoxelNode& node, glm::vec3 pos, int id, u32 limit) -> Snapshot {
	Snapshot before = node.snapshot();
	const glm::ivec3 start = glm::ivec3(glm::floor(pos));
	const int from = node.getVoxel(glm::vec3(start));
	if (from == 0 || from == id) {
		return before;
	}

	struct Hash {
		auto operator()(const glm::ivec3& cell) const noexcept -> usize {
			return (static_cast<usize>(cell.x) * 73856093u) ^ (static_cast<usize>(cell.y) * 19349663u) ^
			       (static_cast<usize>(cell.z) * 83492791u);
		}
	};

	std::unordered_set<glm::ivec3, Hash> seen;
	std::vector<glm::ivec3> stack {start};
	seen.insert(start);
	constexpr std::array<glm::ivec3, 6> k_steps {
	  {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}
	};
	while (!stack.empty() && seen.size() <= limit) {
		const glm::ivec3 cell = stack.back();
		stack.pop_back();
		node.setVoxel(glm::vec3(cell), id);
		for (const glm::ivec3& step : k_steps) {
			const glm::ivec3 next = cell + step;
			if (seen.contains(next) || node.getVoxel(glm::vec3(next)) != from) {
				continue;
			}
			seen.insert(next);
			stack.push_back(next);
		}
	}
	return before;
}

void undo(VoxelNode& node, const Snapshot& snapshot) {
	node.restore(snapshot);
}

}
