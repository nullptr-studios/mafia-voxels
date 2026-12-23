#include "voxel/render/node_registry.hpp"

#include <algorithm>

namespace voxel::render {

namespace {
NodeRegistry* g_registry = nullptr;
}

void NodeRegistry::install(NodeRegistry* registry) noexcept {
	g_registry = registry;
}

auto NodeRegistry::get() noexcept -> NodeRegistry* {
	return g_registry;
}

auto NodeRegistry::add(VoxelNode* node) -> bool {
	std::scoped_lock lock(m_mutex);
	if (std::ranges::find(m_nodes, node) == m_nodes.end()) {
		m_nodes.push_back(node);
	}
	return true;
}

void NodeRegistry::remove(VoxelNode* node) {
	std::scoped_lock lock(m_mutex);
	std::erase(m_nodes, node);
}

auto NodeRegistry::snapshot() const -> std::vector<VoxelNode*> {
	std::scoped_lock lock(m_mutex);
	return m_nodes;
}

auto registerNode(VoxelNode* node) -> bool {
	return g_registry != nullptr && g_registry->add(node);
}

void unregisterNode(VoxelNode* node) {
	if (g_registry != nullptr) {
		g_registry->remove(node);
	}
}

}
