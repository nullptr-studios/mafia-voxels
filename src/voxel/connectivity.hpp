/**
 * @file connectivity.hpp
 * @author dario
 * @date 11/09/2026
 */

#pragma once

#include "brick.hpp"
#include "voxel_constants.hpp"
#include "voxel_volume.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <vector>

namespace voxel {

inline constexpr u32 k_no_component = 0xFFFFFFFFu;

template<typename Visit>
void forEachBrickComponent(const BrickOccupancy& brick, Visit&& visit) {
	if (isFull(brick)) {
		visit(brick);
		return;
	}

	BrickOccupancy remaining = brick;
	while (!isEmpty(remaining)) {
		// x & (~x + 1) isolates the lowest set bit
		BrickOccupancy region {};
		for (u32 z = 0; z < k_brick_dim; ++z) {
			if (remaining[z] != 0ull) {
				region[z] = remaining[z] & (~remaining[z] + 1ull);
				break;
			}
		}

		for (;;) {
			const BrickOccupancy grown = dilate(region) & remaining;
			if (grown == region) {
				break;
			}
			region = grown;
		}

		visit(region);
		remaining = remaining & ~region;
	}
}

[[nodiscard]]
inline auto brickComponents(const BrickOccupancy& brick) -> std::vector<BrickOccupancy> {
	std::vector<BrickOccupancy> out;
	forEachBrickComponent(brick, [&](const BrickOccupancy& part) { out.push_back(part); });
	return out;
}

struct BrickPiece {
	glm::ivec3 brick {0};
	BrickOccupancy voxels {};

	u32 component = 0;
};

struct Connectivity {
	std::vector<BrickPiece> pieces;
	u32 component_count = 0;

	[[nodiscard]]
	auto componentOf(glm::ivec3 voxel) const -> u32 {
		const glm::ivec3 brick(voxel.x >> 3, voxel.y >> 3, voxel.z >> 3);
		const auto x = static_cast<u32>(voxel.x & 7);
		const auto y = static_cast<u32>(voxel.y & 7);
		const auto z = static_cast<u32>(voxel.z & 7);
		for (const BrickPiece& piece : pieces) {
			if (piece.brick == brick && isSolid(piece.voxels, x, y, z)) {
				return piece.component;
			}
		}
		return k_no_component;
	}

	[[nodiscard]]
	auto voxelCount(u32 component) const -> u32 {
		u32 total = 0;
		for (const BrickPiece& piece : pieces) {
			if (piece.component == component) {
				total += popCount(piece.voxels);
			}
		}
		return total;
	}
};

struct ConnectivityCache {
	glm::uvec3 dims {0};
	std::vector<BrickPiece> pieces;
	std::vector<BrickFaces> faces;
};

[[nodiscard]]
VOXEL_API auto analyseConnectivity(const Volume& volume, ConnectivityCache* cache = nullptr) -> Connectivity;

}
