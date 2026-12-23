/**
 * @file voxel_node_utils.hpp
 * @author Xein
 * @date 27 Sep 2026
 */

#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <toast/assets/assets.hpp>
#include <toast/assets/prefab.hpp>
#include <voxel/assets/voxel_model.hpp>
#include <voxel/brush_composer.hpp>
#include <voxel/procedural_pool.hpp>
#include <voxel/voxel_volume.hpp>

namespace voxel::_detail {

enum : u8 {
	k_message_outside = 40,
	k_message_misaligned = 41,
	k_message_no_model = 42,
};

template<typename T>
[[nodiscard]]
auto assetOfType(const assets::Handle<T>& handle, std::string_view type) -> const T* {
	if (!handle.hasValue()) {
		return nullptr;
	}
	const assets::Asset& asset = static_cast<const assets::HandleBase&>(handle).get();
	return asset.type() == type ? static_cast<const T*>(&asset) : nullptr;
}

[[nodiscard]]
inline auto voxelModelOf(const assets::Handle<voxel::VoxelModel>& handle) -> const voxel::VoxelModel* {
	if (!handle.hasValue()) {
		return nullptr;
	}
	const assets::Asset& asset = static_cast<const assets::HandleBase&>(handle).get();
	if (asset.type() == "voxel_model") {
		return static_cast<const voxel::VoxelModel*>(&asset);
	}
	if (asset.type() == "node") {
		return voxel::brushModel(static_cast<const assets::Prefab&>(asset), handle.uid());
	}
	return nullptr;
}

[[nodiscard]]
inline auto instantiateModel(const voxel::VoxelModel& model) -> std::unique_ptr<voxel::Volume> {
	std::optional<voxel::Volume> instance = model.instantiate(voxel::proceduralBrickPool());
	if (!instance.has_value()) {
		return nullptr;
	}
	return std::make_unique<voxel::Volume>(std::move(*instance));
}

}
