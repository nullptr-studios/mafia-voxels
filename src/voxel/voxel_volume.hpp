/**
 * @file voxel_volume.hpp
 * @author dario
 * @date 08/09/2026
 */

#pragma once

#include "brick.hpp"
#include "brick_pool.hpp"
#include "voxel_constants.hpp"

#include <cassert>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <span>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <utility>
#include <vector>

namespace voxel {

static_assert(k_brick_dim == 8, "brickOf and localOf shift and mask by 3 and 7");

[[nodiscard]]
inline auto brickOf(glm::ivec3 voxel) noexcept -> glm::ivec3 {
	return {voxel.x >> 3, voxel.y >> 3, voxel.z >> 3};
}

[[nodiscard]]
inline auto localOf(glm::ivec3 voxel) noexcept -> BrickCoord {
	return BrickCoord {static_cast<u32>(voxel.x & 7), static_cast<u32>(voxel.y & 7), static_cast<u32>(voxel.z & 7)};
}

class VOXEL_API Volume {
public:
	struct VoxelWrite {
		u8 previous_material = k_empty_palette_index;

		bool changed = false;

		bool brick_became_occupied = false;

		bool brick_became_empty = false;
	};

	Volume(BrickPool& pool, glm::uvec3 brick_dims);

	~Volume();

	Volume(const Volume&) = delete;
	auto operator=(const Volume&) -> Volume& = delete;
	Volume(Volume&& other) noexcept;
	auto operator=(Volume&& other) noexcept -> Volume&;

	[[nodiscard]]
	static auto instanceOf(const Volume& source) -> Volume;

	void reshareFrom(const Volume& source);

	[[nodiscard]]
	static auto adoptResized(Volume& source, glm::ivec3 brick_offset, glm::uvec3 brick_dims) -> Volume;

	[[nodiscard]]
	auto brickDims() const noexcept -> glm::uvec3 {
		return m_brick_dims;
	}

	[[nodiscard]]
	auto textureOrigin() const noexcept -> glm::ivec3 {
		return m_texture_origin;
	}

	void setTextureOrigin(glm::ivec3 origin) noexcept { m_texture_origin = origin; }

	[[nodiscard]]
	auto voxelDims() const noexcept -> glm::uvec3 {
		return m_brick_dims * k_brick_dim;
	}

	[[nodiscard]]
	auto brickCount() const noexcept -> u32 {
		return static_cast<u32>(m_entries.size());
	}

	[[nodiscard]]
	auto containsBrick(glm::ivec3 brick) const noexcept -> bool {
		return brick.x >= 0 && brick.y >= 0 && brick.z >= 0 && std::cmp_less(brick.x, m_brick_dims.x) &&
		       std::cmp_less(brick.y, m_brick_dims.y) && std::cmp_less(brick.z, m_brick_dims.z);
	}

	[[nodiscard]]
	auto containsVoxel(glm::ivec3 voxel) const noexcept -> bool {
		return containsBrick(brickOf(voxel));
	}

	[[nodiscard]]
	auto entryAt(glm::ivec3 brick) const noexcept -> BrickEntry {
		if (!containsBrick(brick)) {
			return BrickEntry {};
		}
		return m_entries[entryIndex(brick)];
	}

	[[nodiscard]]
	auto materialAt(glm::ivec3 voxel) const noexcept -> u8 {
		if (!containsVoxel(voxel)) {
			return k_empty_palette_index;
		}

		const BrickEntry entry = m_entries[entryIndex(brickOf(voxel))];
		switch (entry.tag()) {
			case BrickTag::empty: return k_empty_palette_index;
			case BrickTag::uniform: return static_cast<u8>(entry.payload());
			default: break;
		}
		const BrickCoord local = localOf(voxel);
		return m_pool->material(entry.payload())[localIndex(local.x, local.y, local.z)];
	}

	[[nodiscard]]
	auto isSolidAt(glm::ivec3 voxel) const noexcept -> bool {
		return materialAt(voxel) != k_empty_palette_index;
	}

	auto setVoxel(glm::ivec3 voxel, u8 material) -> VoxelWrite;

	void setBrickUniform(glm::ivec3 brick, u8 material);

	auto tryCollapseUniform(glm::ivec3 brick) -> bool;

	auto setBrickMaterial(glm::ivec3 brick, std::span<const u8, k_brick_material_bytes> material) -> bool;

	[[nodiscard]]
	auto takeBrick(glm::ivec3 brick) -> BrickEntry;

	void adoptBrick(glm::ivec3 brick, BrickEntry entry);

	auto clearVoxels(glm::ivec3 brick, const BrickOccupancy& mask) -> bool;

	auto copyBrickFrom(glm::ivec3 brick, const Volume& source, glm::ivec3 source_brick) -> bool;

	struct WritableBrick {
		std::span<u8, k_brick_material_bytes> material;
		BrickOccupancy* occupancy = nullptr;
	};

	auto beginBrickWrite(glm::ivec3 brick) -> std::optional<WritableBrick>;
	void finishBrickWrite(glm::ivec3 brick, bool changed);

	[[nodiscard]]
	auto occupancyPointer(glm::ivec3 brick) const noexcept -> const BrickOccupancy* {
		const BrickEntry entry = entryAt(brick);
		switch (entry.tag()) {
			case BrickTag::empty: return nullptr;
			case BrickTag::uniform: return &k_full_brick;
			default: return &std::as_const(*m_pool).occupancy(entry.payload());
		}
	}

	[[nodiscard]]
	auto neighbourhoodOf(glm::ivec3 brick) const noexcept -> BrickNeighbourhood;

	[[nodiscard]]
	auto solidVoxelCount() const noexcept -> u32 {
		return m_solid_voxels;
	}

	[[nodiscard]]
	auto brickSolidCount(glm::ivec3 brick) const noexcept -> u32 {
		return containsBrick(brick) ? m_brick_solid[entryIndex(brick)] : 0u;
	}

	template<typename Visit>
	void forEachSolidBrick(Visit&& visit) const {
		for (usize word_index = 0; word_index < m_solid_mask.size(); ++word_index) {
			u64 word = m_solid_mask[word_index];
			while (word != 0ull) {
				const auto slot = static_cast<u32>((word_index << 6u) + static_cast<usize>(std::countr_zero(word)));
				word &= word - 1ull;
				visit(brickAtIndex(slot), slot);
			}
		}
	}

	[[nodiscard]]
	auto ownedBrickCount() const -> u32;

	[[nodiscard]]
	auto sharedBrickCount() const -> u32;

	[[nodiscard]]
	auto revision() const noexcept -> u32 {
		return m_revision;
	}

	[[nodiscard]]
	auto pool() const noexcept -> BrickPool* {
		return m_pool;
	}

	[[nodiscard]]
	auto id() const noexcept -> u64 {
		return m_id;
	}

	[[nodiscard]]
	auto dirtyBricksSince(u32 revision) const noexcept -> std::optional<std::span<const u32>>;

	[[nodiscard]]
	auto brickAtIndex(u32 index) const noexcept -> glm::ivec3;

	void discardDirty() const noexcept;

private:
	void markDirty(glm::ivec3 brick);

	[[nodiscard]]
	auto entryIndex(glm::ivec3 brick) const noexcept -> u32 {
		assert(containsBrick(brick));
		return static_cast<u32>(brick.x) + (static_cast<u32>(brick.y) * m_brick_dims.x) +
		       (static_cast<u32>(brick.z) * m_brick_dims.x * m_brick_dims.y);
	}

	auto makeWritable(u32 entry_index) -> u32;

	void releaseOwned();

	void syncBrick(u32 index) noexcept;

	void recountAll() noexcept;

	BrickPool* m_pool = nullptr;
	glm::uvec3 m_brick_dims {0};

	glm::ivec3 m_texture_origin {0};
	std::vector<BrickEntry> m_entries;

	std::vector<u16> m_brick_solid;
	std::vector<u64> m_solid_mask;
	u32 m_solid_voxels = 0;

	u32 m_revision = 0;

	u64 m_id = 0;

	mutable std::vector<u64> m_dirty_mask;
	mutable std::vector<u32> m_dirty_list;
	mutable u32 m_dirty_since = 0;
};

}
