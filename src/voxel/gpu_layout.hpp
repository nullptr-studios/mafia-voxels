/**
 * @file gpu_layout.hpp
 * @author dario
 * @date 13/09/2026
 */

#pragma once

#include "brick_pool.hpp"
#include "palette.hpp"
#include "voxel_constants.hpp"
#include "voxel_volume.hpp"

#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <vector>

namespace voxel::gpu {

inline constexpr u32 k_material_words_per_brick = k_brick_voxel_count / 4;

inline constexpr u32 k_occupancy_words_per_brick = 16;

inline constexpr u32 k_coarse_bricks = 4;

inline constexpr u32 k_palette_entry_words = 8;

inline constexpr u32 k_palette_words = k_palette_size * k_palette_entry_words;

static_assert(k_brick_voxel_count % 4 == 0, "brick material bytes must pack into whole 32-bit words");
static_assert(sizeof(BrickOccupancy) == 64, "occupancy must be eight 64-bit slices");
static_assert(sizeof(PaletteEntry) == k_palette_entry_words * sizeof(u32), "a palette entry must be eight 32-bit words");

struct VolumeRecord {
	u32 brick_dims_x = 0;
	u32 brick_dims_y = 0;
	u32 brick_dims_z = 0;

	u32 grid_offset = 0;

	u32 coarse_dims_x = 0;
	u32 coarse_dims_y = 0;
	u32 coarse_dims_z = 0;

	u32 coarse_offset = 0;

	u32 palette_offset = 0;

	f32 max_emissive = 1.0f;

	u32 glass_offset = UINT32_MAX;

	i32 texture_origin_x = 0;
	i32 texture_origin_y = 0;
	i32 texture_origin_z = 0;
};

inline constexpr u32 k_no_glass = UINT32_MAX;

static_assert(sizeof(VolumeRecord) == 56, "VolumeRecord is mirrored by voxel_dda.slang member for member");
static_assert(offsetof(VolumeRecord, grid_offset) == 12);
static_assert(offsetof(VolumeRecord, coarse_offset) == 28);
static_assert(offsetof(VolumeRecord, palette_offset) == 32);
static_assert(offsetof(VolumeRecord, max_emissive) == 36);
static_assert(offsetof(VolumeRecord, glass_offset) == 40);

struct PackedPool {
	std::vector<u32> materials;

	std::vector<u32> occupancy;
};

struct SceneVolume {
	const Volume* volume = nullptr;
	const Palette* palette = nullptr;
};

struct PackedScene {
	std::vector<VolumeRecord> records;

	std::vector<u32> grids;

	std::vector<u32> coarse;

	std::vector<u32> palettes;
};

struct SceneLayout {
	std::vector<VolumeRecord> records;
	std::vector<u32> palettes;
	u32 grid_words = 0;
	u32 coarse_words = 0;
};

struct PatchRun {
	u32 dst = 0;
	u32 count = 0;
	u32 src = 0;
};

struct PatchSection {
	std::vector<PatchRun> runs;

	std::vector<u32> words;
};

struct TagDelta {
	i32 uniform = 0;
	i32 shared = 0;
	i32 owned = 0;
};

struct ScenePatch {
	u32 pool_slots = 0;

	u32 grid_words = 0;
	u32 coarse_words = 0;
	u32 palette_words = 0;
	u32 record_count = 0;

	PatchSection materials;
	PatchSection occupancy;
	PatchSection grids;
	PatchSection coarse;
	PatchSection palettes;
	PatchSection records;

	std::vector<TagDelta> tags;
};

struct VolumeDirty {
	u32 volume = 0;
	std::span<const u32> bricks;
};

[[nodiscard]]
constexpr auto gridIndex(glm::uvec3 dims, glm::uvec3 brick) noexcept -> u32 {
	return brick.x + (brick.y * dims.x) + (brick.z * dims.x * dims.y);
}

[[nodiscard]]
constexpr auto coarseDims(glm::uvec3 brick_dims) noexcept -> glm::uvec3 {
	return (brick_dims + (k_coarse_bricks - 1u)) / k_coarse_bricks;
}

[[nodiscard]]
constexpr auto glassWords(glm::uvec3 brick_dims) noexcept -> u32 {
	return ((brick_dims.x * brick_dims.y * brick_dims.z) + 31u) / 32u;
}

[[nodiscard]]
VOXEL_API auto paletteHasGlass(const Palette& palette) -> bool;

[[nodiscard]]
VOXEL_API auto brickHasGlass(const BrickPool& pool, BrickEntry entry, const Palette& palette) -> bool;

[[nodiscard]]
VOXEL_API auto glassBricks(const PackedScene& scene, u32 record) -> std::vector<u32>;

[[nodiscard]]
VOXEL_API auto packPool(const BrickPool& pool) -> PackedPool;

[[nodiscard]]
VOXEL_API auto packedPoolSlots(const BrickPool& pool) -> uint32_t;

VOXEL_API void packPoolInto(const BrickPool& pool, uint32_t slots, uint32_t* materials, uint32_t* occupancy);

VOXEL_API void packOccupancyWords(const BrickOccupancy& occupancy, u32* out);

[[nodiscard]]
constexpr auto subBrickBit(glm::uvec3 local) noexcept -> u32 {
	return (local.x & 3u) | ((local.y & 3u) << 2u) | ((local.z & 3u) << 4u);
}

[[nodiscard]]
constexpr auto subBlockShift(glm::uvec3 local) noexcept -> u32 {
	return (local.x & 2u) | ((local.y & 2u) << 2u) | ((local.z & 2u) << 4u);
}

inline constexpr u64 k_sub_block_mask = 0x0033'0033ull;

[[nodiscard]]
VOXEL_API auto packScene(std::span<const SceneVolume> volumes) -> PackedScene;

[[nodiscard]]
VOXEL_API auto packLayout(std::span<const SceneVolume> volumes) -> SceneLayout;

[[nodiscard]]
VOXEL_API auto layoutMatches(const PackedScene& retained, const SceneLayout& layout) -> bool;

[[nodiscard]]
VOXEL_API auto computePatch(
    PackedScene& retained, uint32_t retained_pool_slots, const BrickPool& pool, std::span<const SceneVolume> volumes,
    std::span<const VolumeDirty> dirty, std::span<const uint32_t> appended = {}, uint32_t first_new_palette_word = UINT32_MAX,
    std::span<const uint32_t> rewritten = {}
) -> ScenePatch;

VOXEL_API void applyPatch(PackedPool& pool, PackedScene& scene, const ScenePatch& patch);

[[nodiscard]]
VOXEL_API auto patchWords(const ScenePatch& patch) -> usize;

[[nodiscard]]
VOXEL_API auto sampleMaterial(const PackedPool& pool, const PackedScene& scene, u32 volume, glm::ivec3 voxel) -> u8;

[[nodiscard]]
VOXEL_API auto sampleSolid(const PackedPool& pool, const PackedScene& scene, u32 volume, glm::ivec3 voxel) -> bool;

[[nodiscard]]
VOXEL_API auto pooledSubBrick(const PackedPool& pool, u32 slot, glm::uvec3 local) -> u64;

[[nodiscard]]
VOXEL_API auto sampleCoarse(const PackedScene& scene, u32 volume, glm::ivec3 cell) -> bool;

[[nodiscard]]
VOXEL_API auto samplePaletteEntry(const PackedScene& scene, u32 volume, u8 index) -> PaletteEntry;

}
