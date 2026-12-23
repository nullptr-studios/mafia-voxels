/**
 * @file voxel_scene_patcher.hpp
 * @author Xein
 * @date 08 Dec 2026
 */

#pragma once

#include "renderer/voxel/voxel_change_history.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>
#include <voxel/brick_pool.hpp>
#include <voxel/gpu_layout.hpp>

namespace renderer {

class VoxelScenePatcher {
public:
	struct Patched {
		voxel::gpu::ScenePatch patch;
		std::vector<uint64_t> record_rids;
		std::vector<glm::uvec3> record_dims;
	};

	void adopt(const voxel::gpu::PackedScene& scene, uint32_t pool_slots, std::vector<uint64_t> node_rids);

	[[nodiscard]]
	auto tryPatch(
	    const voxel::BrickPool& pool, std::span<const voxel::gpu::SceneVolume> volumes, std::span<const uint64_t> node_rids,
	    std::span<const VolumeDelta> deltas
	) -> std::optional<Patched>;

	void reset();

	[[nodiscard]]
	auto valid() const noexcept -> bool {
		return m_valid;
	}

	[[nodiscard]]
	auto scene() const noexcept -> const voxel::gpu::PackedScene& {
		return m_scene;
	}

	[[nodiscard]]
	auto poolSlots() const noexcept -> uint32_t {
		return m_pool_slots;
	}

private:
	[[nodiscard]]
	auto paletteMatches(const voxel::gpu::VolumeRecord& record, const voxel::Palette& palette) const -> bool;

	auto findOrAppendPalette(const voxel::Palette& palette) -> uint32_t;

	voxel::gpu::PackedScene m_scene;
	uint32_t m_pool_slots = 0;
	std::vector<uint64_t> m_node_rids;
	std::unordered_map<uint64_t, uint32_t> m_live_record;
	std::vector<std::pair<const voxel::Palette*, uint32_t>> m_record_palettes;
	uint64_t m_dead_grid_words = 0;
	bool m_valid = false;
};

}
