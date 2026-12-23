/**
 * @file node_registry.hpp
 * @author Xein
 * @date 7 Dec 2026
 */

#pragma once

#include <mutex>
#include <toast/types.hpp>
#include <vector>

namespace voxel {
class VoxelNode;
}

namespace voxel::render {

class NodeRegistry {
public:
	static void install(NodeRegistry* registry) noexcept;
	[[nodiscard]]
	static auto get() noexcept -> NodeRegistry*;

	auto add(VoxelNode* node) -> bool;
	void remove(VoxelNode* node);

	[[nodiscard]]
	auto snapshot() const -> std::vector<VoxelNode*>;

private:
	mutable std::mutex m_mutex;
	std::vector<VoxelNode*> m_nodes;
};

auto registerNode(VoxelNode* node) -> bool;
void unregisterNode(VoxelNode* node);

}
