/**
 * @file voxel_module.hpp
 * @author Xein
 * @date 8 Dec 2026
 */

#pragma once

#include "voxel/render/node_registry.hpp"

#include <toast/events/listener.hpp>
#include <toast/extensions/extension.hpp>

namespace voxel {

class VoxelModule {
public:
	VoxelModule();
	~VoxelModule();

	void init(toast::ExtensionContext& ctx);

	void unload();

	void destroy();

private:
	render::NodeRegistry m_registry;
	::event::Listener m_listener;
};

}
