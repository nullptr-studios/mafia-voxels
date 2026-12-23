/**
 * @file surface.hpp
 * @author dario
 * @date 10/09/2026
 */

#pragma once

#include "brick.hpp"
#include "voxel_constants.hpp"
#include "voxel_volume.hpp"

#include <bit>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <span>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <unordered_map>
#include <vector>

namespace voxel {

enum class VoxelClass : u8 {
	empty = 0,
	inside = 1,
	face = 2,
	edge = 3,
	corner = 4,
};

inline constexpr u8 k_normal_direction_count = 26;

inline constexpr u8 k_normal_undefined = 26;

[[nodiscard]]
inline auto normalIndexOf(glm::ivec3 direction) noexcept -> u8 {
	if (direction.x == 0 && direction.y == 0 && direction.z == 0) {
		return k_normal_undefined;
	}
	const int raw = (direction.x + 1) + ((direction.y + 1) * 3) + ((direction.z + 1) * 9);
	return static_cast<u8>(raw < 13 ? raw : raw - 1);
}

[[nodiscard]]
inline auto normalDirection(u8 index) noexcept -> glm::ivec3 {
	if (index >= k_normal_direction_count) {
		return glm::ivec3(0);
	}
	const int raw = index < 13 ? index : index + 1;
	return {(raw % 3) - 1, ((raw / 3) % 3) - 1, (raw / 9) - 1};
}

[[nodiscard]]
constexpr auto packClassification(VoxelClass type, u8 normal) noexcept -> u8 {
	return static_cast<u8>(static_cast<u8>(type) | (normal << 3));
}

[[nodiscard]]
constexpr auto classOf(u8 classification) noexcept -> VoxelClass {
	return static_cast<VoxelClass>(classification & 7u);
}

[[nodiscard]]
constexpr auto normalOf(u8 classification) noexcept -> u8 {
	return static_cast<u8>(classification >> 3);
}

[[nodiscard]]
inline auto classifyFromNeighbours(
    bool solid_neg_x, bool solid_pos_x, bool solid_neg_y, bool solid_pos_y, bool solid_neg_z, bool solid_pos_z
) noexcept -> u8 {
	const int exposed = static_cast<int>(!solid_neg_x) + static_cast<int>(!solid_pos_x) + static_cast<int>(!solid_neg_y) +
	                    static_cast<int>(!solid_pos_y) + static_cast<int>(!solid_neg_z) + static_cast<int>(!solid_pos_z);
	if (exposed == 0) {
		return packClassification(VoxelClass::inside, k_normal_undefined);
	}

	// subtracting flags cancels to (0,0,0) for an isolated voxel which reads as undefined and gets dropped
	const auto axis = [](bool solid_pos, bool solid_neg) -> int {
		if (!solid_pos) {
			return 1;
		}
		return solid_neg ? 0 : -1;
	};
	const glm::ivec3 direction(axis(solid_pos_x, solid_neg_x), axis(solid_pos_y, solid_neg_y), axis(solid_pos_z, solid_neg_z));
	const u8 normal = normalIndexOf(direction);

	VoxelClass type = VoxelClass::corner;
	if (normal != k_normal_undefined) {
		if (exposed == 1) {
			type = VoxelClass::face;
		} else if (exposed == 2) {
			type = VoxelClass::edge;
		}
	}
	return packClassification(type, normal);
}

[[nodiscard]]
constexpr auto faceBit(int axis, bool positive) noexcept -> u8 {
	return static_cast<u8>(1u << ((static_cast<unsigned>(axis) * 2u) + (positive ? 1u : 0u)));
}

inline constexpr u8 k_all_faces_exposed = 0x3F;

[[nodiscard]]
constexpr auto exposureMask(
    bool solid_neg_x, bool solid_pos_x, bool solid_neg_y, bool solid_pos_y, bool solid_neg_z, bool solid_pos_z
) noexcept -> u8 {
	return static_cast<u8>(
	    (solid_neg_x ? 0u : 1u) | (solid_pos_x ? 0u : 2u) | (solid_neg_y ? 0u : 4u) | (solid_pos_y ? 0u : 8u) |
	    (solid_neg_z ? 0u : 16u) | (solid_pos_z ? 0u : 32u)
	);
}

struct SurfaceVoxel {
	u16 local_index = 0;
	u8 classification = 0;
	u8 exposure = 0;

	[[nodiscard]]
	constexpr auto operator==(const SurfaceVoxel&) const noexcept -> bool = default;
};

static_assert(sizeof(SurfaceVoxel) == 4, "a surface list entry must be four bytes");

inline void
    buildBrickSurfaceInto(const BrickOccupancy& brick, const BrickNeighbourhood& neighbours, std::vector<SurfaceVoxel>& out) {
	const BrickOccupancy neg_x = neighboursNegX(brick, neighbours.neg_x);
	const BrickOccupancy pos_x = neighboursPosX(brick, neighbours.pos_x);
	const BrickOccupancy neg_y = neighboursNegY(brick, neighbours.neg_y);
	const BrickOccupancy pos_y = neighboursPosY(brick, neighbours.pos_y);
	const BrickOccupancy neg_z = neighboursNegZ(brick, neighbours.neg_z);
	const BrickOccupancy pos_z = neighboursPosZ(brick, neighbours.pos_z);

	const BrickOccupancy shell = brick & ~(neg_x & pos_x & neg_y & pos_y & neg_z & pos_z);

	for (u32 z = 0; z < k_brick_dim; ++z) {
		u64 word = shell[z];
		while (word != 0ull) {
			const auto bit = static_cast<u32>(std::countr_zero(word));
			word &= word - 1ull;
			const u64 mask = 1ull << bit;

			const bool solid_neg_x = (neg_x[z] & mask) != 0ull;
			const bool solid_pos_x = (pos_x[z] & mask) != 0ull;
			const bool solid_neg_y = (neg_y[z] & mask) != 0ull;
			const bool solid_pos_y = (pos_y[z] & mask) != 0ull;
			const bool solid_neg_z = (neg_z[z] & mask) != 0ull;
			const bool solid_pos_z = (pos_z[z] & mask) != 0ull;

			SurfaceVoxel entry;
			entry.local_index = static_cast<u16>((z * 64u) + bit);
			entry.classification = classifyFromNeighbours(solid_neg_x, solid_pos_x, solid_neg_y, solid_pos_y, solid_neg_z, solid_pos_z);
			entry.exposure = exposureMask(solid_neg_x, solid_pos_x, solid_neg_y, solid_pos_y, solid_neg_z, solid_pos_z);
			out.push_back(entry);
		}
	}
}

[[nodiscard]]
inline auto buildBrickSurface(const BrickOccupancy& brick, const BrickNeighbourhood& neighbours) -> std::vector<SurfaceVoxel> {
	std::vector<SurfaceVoxel> out;
	out.reserve(popCount(brick));
	buildBrickSurfaceInto(brick, neighbours, out);
	return out;
}

class VOXEL_API VolumeSurface {
public:
	void rebuild(const Volume& volume);

	void rebuildBrick(const Volume& volume, glm::ivec3 brick);

	void repairAround(const Volume& volume, glm::ivec3 voxel);

	void repairBrickRegion(const Volume& volume, glm::ivec3 brick);

	void repairBricks(const Volume& volume, std::span<const glm::ivec3> dirty);

	[[nodiscard]]
	auto brickSurface(glm::ivec3 brick) const -> std::span<const SurfaceVoxel>;

	[[nodiscard]]
	auto surfaceVoxelCount() const -> usize;

	[[nodiscard]]
	auto populatedBrickCount() const noexcept -> usize {
		return m_bricks.size();
	}

	[[nodiscard]]
	auto brickDims() const noexcept -> glm::uvec3 {
		return m_brick_dims;
	}

	template<typename Callback>
	void forEachPopulatedBrick(Callback&& callback) const {
		for (const auto& [slot, voxels] : m_bricks) {
			(void)voxels;
			const glm::ivec3 brick {
			  static_cast<i32>(slot % m_brick_dims.x),
			  static_cast<i32>((slot / m_brick_dims.x) % m_brick_dims.y),
			  static_cast<i32>(slot / (m_brick_dims.x * m_brick_dims.y)),
			};
			callback(brick);
		}
	}

private:
	[[nodiscard]]
	auto contains(glm::ivec3 brick) const noexcept -> bool;

	[[nodiscard]]
	auto slotOf(glm::ivec3 brick) const noexcept -> u32;

	glm::uvec3 m_brick_dims {0};

	std::unordered_map<u32, std::shared_ptr<const std::vector<SurfaceVoxel>>> m_bricks;
};

}
