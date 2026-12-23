/**
 * @file voxel_edit.hpp
 * @author Xein
 * @date 25 Sep 2026
 */

#pragma once

#include "stamp.hpp"
#include "voxel_volume.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <span>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <vector>

namespace voxel {

enum class WriteMode : u8 {
	replace,
	empty_only,
	solid_only,
	match,
};

[[nodiscard]]
constexpr auto canWrite(u8 current, WriteMode mode, u8 match_id) noexcept -> bool {
	switch (mode) {
		case WriteMode::replace: return true;
		case WriteMode::empty_only: return current == k_empty_palette_index;
		case WriteMode::solid_only: return current != k_empty_palette_index;
		case WriteMode::match: return current == match_id;
	}
	return false;
}

[[nodiscard]]
constexpr auto canAdd(u8 id, WriteMode mode, u8 match_id) noexcept -> bool {
	return id != k_empty_palette_index && canWrite(k_empty_palette_index, mode, match_id);
}

struct EditBounds {
	glm::ivec3 min {0};
	glm::ivec3 max {-1};

	[[nodiscard]]
	auto empty() const noexcept -> bool {
		return glm::any(glm::lessThan(max, min));
	}
};

struct EditResult {
	u32 changed = 0;

	bool pool_exhausted = false;

	auto operator+=(const EditResult& other) noexcept -> EditResult& {
		changed += other.changed;
		pool_exhausted = pool_exhausted || other.pool_exhausted;
		return *this;
	}
};

struct WriteBrush {
	u8 id = k_empty_palette_index;
	WriteMode mode = WriteMode::replace;
	u8 match_id = k_empty_palette_index;
};

struct Region {
	glm::ivec3 size {0};
	std::vector<u8> ids;
};

[[nodiscard]]
VOXEL_API auto boxBounds(glm::ivec3 a, glm::ivec3 b) noexcept -> EditBounds;

[[nodiscard]]
VOXEL_API auto sphereBounds(glm::vec3 center, f32 radius) noexcept -> EditBounds;

[[nodiscard]]
VOXEL_API auto segmentBounds(glm::vec3 a, glm::vec3 b, f32 radius) noexcept -> EditBounds;

[[nodiscard]]
VOXEL_API auto placedBounds(glm::uvec3 piece_brick_dims, const LatticePlacement& placement) noexcept -> EditBounds;

[[nodiscard]]
VOXEL_API auto boundsUnion(const EditBounds& a, const EditBounds& b) noexcept -> EditBounds;

[[nodiscard]]
VOXEL_API auto occupiedBounds(const Volume& volume) -> std::optional<EditBounds>;

VOXEL_API auto fillBox(Volume& volume, glm::ivec3 a, glm::ivec3 b, const WriteBrush& brush) -> EditResult;
VOXEL_API auto fillSphere(Volume& volume, glm::vec3 center, f32 radius, const WriteBrush& brush) -> EditResult;
VOXEL_API auto fillCylinder(Volume& volume, glm::vec3 a, glm::vec3 b, f32 radius, const WriteBrush& brush) -> EditResult;
VOXEL_API auto fillCapsule(Volume& volume, glm::vec3 a, glm::vec3 b, f32 radius, const WriteBrush& brush) -> EditResult;

VOXEL_API auto replaceId(Volume& volume, u8 from, u8 to) -> EditResult;

VOXEL_API auto slice(Volume& volume, glm::vec3 point, glm::vec3 normal, int side) -> EditResult;

[[nodiscard]]
VOXEL_API auto collectFace(const Volume& volume, glm::ivec3 start, glm::ivec3 normal, usize limit = usize {1} << 20)
    -> std::vector<glm::ivec3>;

VOXEL_API auto extrudeFace(Volume& volume, std::span<const glm::ivec3> face, glm::ivec3 normal, int distance) -> EditResult;

[[nodiscard]]
VOXEL_API auto copyRegion(const Volume& volume, glm::ivec3 a, glm::ivec3 b) -> Region;

VOXEL_API auto pasteRegion(Volume& volume, const Region& region, glm::ivec3 at, WriteMode mode, u8 match_id) -> EditResult;

VOXEL_API auto stampVolume(
    Volume& target, const Volume& piece, const LatticePlacement& placement, const PaletteRemapTable& remap, WriteMode mode,
    u8 match_id
) -> EditResult;

VOXEL_API auto carveVolume(Volume& target, const Volume& piece, const LatticePlacement& placement) -> EditResult;

VOXEL_API auto fillRoundBox(Volume& volume, glm::ivec3 a, glm::ivec3 b, f32 radius, const WriteBrush& brush) -> EditResult;

VOXEL_API auto fillEllipsoid(Volume& volume, glm::ivec3 a, glm::ivec3 b, const WriteBrush& brush) -> EditResult;

VOXEL_API auto clipByPlanes(Volume& volume, std::span<const glm::vec4> planes) -> EditResult;

[[nodiscard]]
VOXEL_API auto complementPlane(glm::vec4 plane) noexcept -> glm::vec4;

enum class TileFit : u8 {
	crop,
	stretch,
	center,
};

enum class TileAnchor : u8 {
	min,
	center,
	max,
};

struct TileOptions {
	TileFit fit = TileFit::crop;
	std::array<TileAnchor, 3> anchor {TileAnchor::min, TileAnchor::min, TileAnchor::min};
	glm::ivec3 offset {0};
	glm::bvec3 mirror {false};
};

VOXEL_API auto tileVolume(
    Volume& target, const Volume& pattern, glm::ivec3 a, glm::ivec3 b, const TileOptions& options, const PaletteRemapTable& remap,
    WriteMode mode = WriteMode::replace, u8 match_id = k_empty_palette_index
) -> EditResult;

VOXEL_API auto tileLine(
    Volume& target, const Volume& pattern, int axis, glm::ivec3 origin, i32 length, i32 phase, const PaletteRemapTable& remap,
    WriteMode mode = WriteMode::replace, u8 match_id = k_empty_palette_index
) -> EditResult;

VOXEL_API auto floodFill(Volume& volume, glm::ivec3 seed, u8 id) -> EditResult;

struct VolumeHit {
	glm::ivec3 voxel {0};
	glm::ivec3 normal {0};
	f32 t = 0.0f;
};

[[nodiscard]]
VOXEL_API auto raycast(const Volume& volume, glm::vec3 origin, glm::vec3 direction, f32 max_t) -> std::optional<VolumeHit>;

[[nodiscard]]
VOXEL_API auto idHistogram(const Volume& volume) -> std::array<u32, k_palette_size>;

[[nodiscard]]
VOXEL_API auto snapOrientation(const glm::mat3& rotation) noexcept -> LatticeOrientation;

[[nodiscard]]
VOXEL_API auto dominantAxis(glm::vec3 normal) noexcept -> glm::ivec3;

}
