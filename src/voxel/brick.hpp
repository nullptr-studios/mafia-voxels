/**
 * @file brick.hpp
 * @author dario
 * @date 08/09/2026
 * @api VOXEL_API
 */

#pragma once

#include "voxel_constants.hpp"

#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <toast/types.hpp>

namespace voxel {

struct BrickOccupancy {
	std::array<u64, k_brick_dim> slices {};

	[[nodiscard]]
	constexpr auto operator[](u32 z) noexcept -> u64& {
		assert(z < k_brick_dim);
		return slices[z];
	}

	[[nodiscard]]
	constexpr auto operator[](u32 z) const noexcept -> const u64& {
		assert(z < k_brick_dim);
		return slices[z];
	}

	[[nodiscard]]
	constexpr auto operator==(const BrickOccupancy&) const noexcept -> bool = default;
};

inline constexpr BrickOccupancy k_empty_brick {};

inline constexpr BrickOccupancy k_full_brick {
  {~0ull, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull}
};

inline constexpr u64 k_column_x_min = 0x0101010101010101ull;

inline constexpr u64 k_column_x_max = 0x8080808080808080ull;

inline constexpr u64 k_row_y_min = 0x00000000000000FFull;

inline constexpr u64 k_row_y_max = 0xFF00000000000000ull;

[[nodiscard]]
constexpr auto localIndex(const u32 x, const u32 y, const u32 z) noexcept -> u32 {
	assert(x < k_brick_dim && y < k_brick_dim && z < k_brick_dim);
	return x + (y * k_brick_dim) + (z * k_brick_dim * k_brick_dim);
}

struct BrickCoord {
	u32 x = 0;
	u32 y = 0;
	u32 z = 0;

	[[nodiscard]]
	constexpr auto operator==(const BrickCoord&) const noexcept -> bool = default;
};

[[nodiscard]]
constexpr auto localFromIndex(u32 index) noexcept -> BrickCoord {
	assert(index < k_brick_voxel_count);
	return BrickCoord {index & 7u, (index >> 3u) & 7u, index >> 6u};
}

[[nodiscard]]
constexpr auto sliceBit(u32 x, u32 y) noexcept -> u32 {
	assert(x < k_brick_dim && y < k_brick_dim);
	return (y * k_brick_dim) + x;
}

[[nodiscard]]
constexpr auto isSolid(const BrickOccupancy& brick, u32 x, u32 y, u32 z) noexcept -> bool {
	assert(z < k_brick_dim);
	return ((brick[z] >> sliceBit(x, y)) & 1ull) != 0ull;
}

[[nodiscard]]
constexpr auto isSolid(const BrickOccupancy& brick, u32 local_index) noexcept -> bool {
	const BrickCoord c = localFromIndex(local_index);
	return isSolid(brick, c.x, c.y, c.z);
}

constexpr void setSolid(BrickOccupancy& brick, u32 x, u32 y, u32 z, bool solid) noexcept {
	assert(z < k_brick_dim);
	const u64 bit = 1ull << sliceBit(x, y);
	if (solid) {
		brick[z] |= bit;
	} else {
		brick[z] &= ~bit;
	}
}

constexpr void setSolid(BrickOccupancy& brick, u32 local_index, bool solid) noexcept {
	const BrickCoord c = localFromIndex(local_index);
	setSolid(brick, c.x, c.y, c.z, solid);
}

[[nodiscard]]
constexpr auto isEmpty(const BrickOccupancy& brick) noexcept -> bool {
	for (u64 slice : brick.slices) {
		if (slice != 0ull) {
			return false;
		}
	}
	return true;
}

[[nodiscard]]
constexpr auto isFull(const BrickOccupancy& brick) noexcept -> bool {
	for (u64 slice : brick.slices) {
		if (slice != ~0ull) {
			return false;
		}
	}
	return true;
}

[[nodiscard]]
constexpr auto popCount(const BrickOccupancy& brick) noexcept -> u32 {
	u32 total = 0;
	for (u64 slice : brick.slices) {
		total += static_cast<u32>(std::popcount(slice));
	}
	return total;
}

template<typename Visit>
constexpr void forEachSetVoxel(const BrickOccupancy& mask, Visit&& visit) {
	for (u32 z = 0; z < k_brick_dim; ++z) {
		u64 word = mask[z];
		while (word != 0ull) {
			const auto bit = static_cast<u32>(std::countr_zero(word));
			word &= word - 1ull;
			visit((z * k_brick_dim * k_brick_dim) + bit, bit & 7u, bit >> 3u, z);
		}
	}
}

struct BrickExtent {
	BrickCoord min;
	BrickCoord max;
};

[[nodiscard]]
constexpr auto occupiedExtent(const BrickOccupancy& brick) noexcept -> BrickExtent {
	u64 merged = 0;
	u32 z_min = k_brick_dim;
	u32 z_max = 0;
	for (u32 z = 0; z < k_brick_dim; ++z) {
		if (brick[z] != 0ull) {
			merged |= brick[z];
			z_min = z < z_min ? z : z_min;
			z_max = z;
		}
	}

	u32 columns = 0;
	u32 y_min = k_brick_dim;
	u32 y_max = 0;
	for (u32 y = 0; y < k_brick_dim; ++y) {
		const auto row = static_cast<u32>((merged >> (y * k_brick_dim)) & 0xFFull);
		if (row != 0u) {
			columns |= row;
			y_min = y < y_min ? y : y_min;
			y_max = y;
		}
	}

	return {
	  .min = {      static_cast<u32>(std::countr_zero(columns)), y_min, z_min},
	  .max = {31u - static_cast<u32>(std::countl_zero(columns)), y_max, z_max},
	};
}

[[nodiscard]]
constexpr auto operator&(const BrickOccupancy& a, const BrickOccupancy& b) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out[z] = a[z] & b[z];
	}
	return out;
}

[[nodiscard]]
constexpr auto operator|(const BrickOccupancy& a, const BrickOccupancy& b) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out[z] = a[z] | b[z];
	}
	return out;
}

[[nodiscard]]
constexpr auto operator~(const BrickOccupancy& a) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out[z] = ~a[z];
	}
	return out;
}

[[nodiscard]]
constexpr auto neighboursNegX(const BrickOccupancy& brick, const BrickOccupancy* adjacent = nullptr) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out[z] = (brick[z] & ~k_column_x_max) << 1;
		if (adjacent != nullptr) {
			out[z] |= ((*adjacent)[z] >> 7) & k_column_x_min;
		}
	}
	return out;
}

[[nodiscard]]
constexpr auto neighboursPosX(const BrickOccupancy& brick, const BrickOccupancy* adjacent = nullptr) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out[z] = (brick[z] & ~k_column_x_min) >> 1;
		if (adjacent != nullptr) {
			out[z] |= ((*adjacent)[z] << 7) & k_column_x_max;
		}
	}
	return out;
}

[[nodiscard]]
constexpr auto neighboursNegY(const BrickOccupancy& brick, const BrickOccupancy* adjacent = nullptr) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out[z] = brick[z] << k_brick_dim;
		if (adjacent != nullptr) {
			out[z] |= (*adjacent)[z] >> 56;
		}
	}
	return out;
}

[[nodiscard]]
constexpr auto neighboursPosY(const BrickOccupancy& brick, const BrickOccupancy* adjacent = nullptr) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out[z] = brick[z] >> k_brick_dim;
		if (adjacent != nullptr) {
			out[z] |= (*adjacent)[z] << 56;
		}
	}
	return out;
}

[[nodiscard]]
constexpr auto neighboursNegZ(const BrickOccupancy& brick, const BrickOccupancy* adjacent = nullptr) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	out[0] = adjacent != nullptr ? (*adjacent)[k_brick_dim - 1] : 0ull;
	for (u32 z = 1; z < k_brick_dim; ++z) {
		out[z] = brick[z - 1];
	}
	return out;
}

[[nodiscard]]
constexpr auto neighboursPosZ(const BrickOccupancy& brick, const BrickOccupancy* adjacent = nullptr) noexcept -> BrickOccupancy {
	BrickOccupancy out {};
	for (u32 z = 0; z + 1 < k_brick_dim; ++z) {
		out[z] = brick[z + 1];
	}
	out[k_brick_dim - 1] = adjacent != nullptr ? (*adjacent)[0] : 0ull;
	return out;
}

struct BrickNeighbourhood {
	const BrickOccupancy* neg_x = nullptr;
	const BrickOccupancy* pos_x = nullptr;
	const BrickOccupancy* neg_y = nullptr;
	const BrickOccupancy* pos_y = nullptr;
	const BrickOccupancy* neg_z = nullptr;
	const BrickOccupancy* pos_z = nullptr;
};

[[nodiscard]]
constexpr auto interior(const BrickOccupancy& brick, const BrickNeighbourhood& neighbours = {}) noexcept -> BrickOccupancy {
	return brick & neighboursNegX(brick, neighbours.neg_x) & neighboursPosX(brick, neighbours.pos_x) &
	       neighboursNegY(brick, neighbours.neg_y) & neighboursPosY(brick, neighbours.pos_y) &
	       neighboursNegZ(brick, neighbours.neg_z) & neighboursPosZ(brick, neighbours.pos_z);
}

[[nodiscard]]
constexpr auto surfaceShell(const BrickOccupancy& brick, const BrickNeighbourhood& neighbours = {}) noexcept -> BrickOccupancy {
	return brick & ~interior(brick, neighbours);
}

[[nodiscard]]
constexpr auto dilate(const BrickOccupancy& brick) noexcept -> BrickOccupancy {
	return brick | neighboursNegX(brick) | neighboursPosX(brick) | neighboursNegY(brick) | neighboursPosY(brick) |
	       neighboursNegZ(brick) | neighboursPosZ(brick);
}

[[nodiscard]]
constexpr auto gatherColumn(u64 slice) noexcept -> u64 {
	return ((slice & k_column_x_min) * 0x0102040810204080ull) >> 56;
}

[[nodiscard]]
constexpr auto faceNegX(const BrickOccupancy& brick) noexcept -> u64 {
	u64 out = 0;
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out |= gatherColumn(brick[z]) << (z * k_brick_dim);
	}
	return out;
}

[[nodiscard]]
constexpr auto facePosX(const BrickOccupancy& brick) noexcept -> u64 {
	u64 out = 0;
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out |= gatherColumn(brick[z] >> (k_brick_dim - 1)) << (z * k_brick_dim);
	}
	return out;
}

static_assert(gatherColumn(0x0100000000000001ull) == 0x81ull && gatherColumn(0x8080808080808080ull >> 7) == 0xFFull);

[[nodiscard]]
constexpr auto faceNegY(const BrickOccupancy& brick) noexcept -> u64 {
	u64 out = 0;
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out |= (brick[z] & k_row_y_min) << (z * k_brick_dim);
	}
	return out;
}

[[nodiscard]]
constexpr auto facePosY(const BrickOccupancy& brick) noexcept -> u64 {
	u64 out = 0;
	for (u32 z = 0; z < k_brick_dim; ++z) {
		out |= (brick[z] >> 56) << (z * k_brick_dim);
	}
	return out;
}

[[nodiscard]]
constexpr auto faceNegZ(const BrickOccupancy& brick) noexcept -> u64 {
	return brick[0];
}

[[nodiscard]]
constexpr auto facePosZ(const BrickOccupancy& brick) noexcept -> u64 {
	return brick[k_brick_dim - 1];
}

struct BrickFaces {
	u64 neg_x = 0;
	u64 pos_x = 0;
	u64 neg_y = 0;
	u64 pos_y = 0;
	u64 neg_z = 0;
	u64 pos_z = 0;

	[[nodiscard]]
	constexpr auto operator==(const BrickFaces&) const noexcept -> bool = default;
};

[[nodiscard]]
constexpr auto computeFaces(const BrickOccupancy& brick) noexcept -> BrickFaces {
	return BrickFaces {faceNegX(brick), facePosX(brick), faceNegY(brick), facePosY(brick), faceNegZ(brick), facePosZ(brick)};
}

[[nodiscard]]
constexpr auto facesConnect(u64 face_a, u64 face_b) noexcept -> bool {
	return (face_a & face_b) != 0ull;
}

}
