#include "voxel/voxel_module.hpp"

#include "voxel/picker.hpp"
#include "voxel/voxel_params.hpp"

#include <array>
#include <cstdlib>
#include <toast/assets/assets.hpp>
#include <toast/events/listener.hpp>
#include <toast/extensions/extension.hpp>
#include <toast/log.hpp>
#include <toast/reflect/reflect_node.hpp>
#include <toast/scripting/lua.hpp>
#include <toast/settings/registry.hpp>
#include <voxel/brush_composer.hpp>
#include <voxel/render/node_registry.hpp>
#include <voxel/voxel_edit.hpp>

namespace voxel {

using namespace toast;

namespace {

void registerNodeAliases() {
	constexpr std::array k_renamed_nodes = {
	  "VoxelNode",
	  "VoxelVolume",
	  "VoxelGroup",
	  "VoxelPiece",
	  "VoxelMesh",
	  "VoxelBucket",
	  "VoxelLine",
	  "VoxelBrush",
	  "ProceduralVoxel",
	  "FillVolume",
	  "CarveVolume",
	  "PaintVolume",
	};
	for (const char* name : k_renamed_nodes) {
		toast::NodeRegistry::registerAlias(std::string("toast::") + name, std::string("voxel::") + name);
	}
}

void bindLua(toast::lua::Namespace ns) {
	ns.enumeration<WriteMode>(
	    "WriteMode",
	    {
	      {  "Replace",    WriteMode::replace},
	      {"EmptyOnly", WriteMode::empty_only},
	      {"SolidOnly", WriteMode::solid_only},
	      {    "Match",      WriteMode::match}
	}
	);
}

}

VoxelModule::VoxelModule() = default;

VoxelModule::~VoxelModule() = default;

void VoxelModule::init(toast::ExtensionContext& ctx) {
	createVoxelParams();
	toast::params::Registry::get().loadFreshGroups();

	registerNodeAliases();
	bindLua(ctx.lua());
	render::NodeRegistry::install(&m_registry);
	installPicker();

	m_listener.subscribe<event::AssetReloaded>([](const event::AssetReloaded& reloaded) {
		if (reloaded.type == "node" || reloaded.type == "script" || reloaded.type == "voxel_model" ||
		    reloaded.type == "voxel_palette") {
			invalidateBrushes();
		}
		return false;
	});
}

void VoxelModule::unload() { }

void VoxelModule::destroy() {
	removePicker();
	render::NodeRegistry::install(nullptr);
	destroyVoxelParams();
}

}
