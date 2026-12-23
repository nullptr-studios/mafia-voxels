/**
 * @file voxel_editor.cpp
 * @author Xein
 * @date 15 Dec 2026
 */

#include "voxel/editor/voxel_editor.hpp"

#include "voxel/editor/voxel_tool.hpp"

#include <renderer/nodes/animation_player.hpp>
#include <renderer/nodes/skeletal_node.hpp>
#include <toast/services.hpp>
#include <voxel/nodes/voxel_node.hpp>
#include <voxel/voxel_constants.hpp>

namespace voxel {

VoxelEditor::VoxelEditor() = default;

VoxelEditor::~VoxelEditor() = default;

void VoxelEditor::update() {
	auto* host = toast::services::get<editor::IWorkspaceHost>();
	if (host == m_host && (host == nullptr || host->instance() == m_instance)) {
		return;
	}
	// a different host means the old one is gone
	detach(false);
	if (host != nullptr) {
		attach(*host);
	}
}

void VoxelEditor::unload() {
	auto* host = toast::services::get<editor::IWorkspaceHost>();
	detach(host != nullptr && host == m_host && host->instance() == m_instance);
}

void VoxelEditor::attach(editor::IWorkspaceHost& host) {
	m_host = &host;
	m_instance = host.instance();
	m_tool = std::make_unique<VoxelTool>(host);
	host.registerTool(m_tool.get());

	m_registrations.push_back(host.registerPreviewTicker([](toast::Node& node) {
		// reflect_cast, not dynamic_cast - this engine deliberately has no RTTI/vtable-based dispatch for Node
		if (auto* player = reflect_cast<renderer::AnimationPlayer>(&node)) {
			player->tick();
			return true;
		}
		if (auto* skeletal = reflect_cast<renderer::SkeletalNode>(&node)) {
			skeletal->tick();
			return true;
		}
		return false;
	}));
	m_registrations.push_back(host.registerPlayHook([] { VoxelNode::refreshQueuedVolumes(); }));
	host.setRulerSnapStep(k_voxel_size);
}

void VoxelEditor::detach(bool host_alive) {
	if (host_alive && m_host != nullptr) {
		if (m_tool != nullptr) {
			m_tool->release();
			m_host->unregisterTool(m_tool.get());
		}
		for (const u64 id : m_registrations) {
			m_host->unregister(id);
		}
	}
	m_tool.reset();
	m_registrations.clear();
	m_host = nullptr;
	m_instance = 0;
}

}
