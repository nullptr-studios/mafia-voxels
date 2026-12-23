/**
 * @file procedural_compose.hpp
 * @author Xein
 * @date 19 Nov 2026
 */

#pragma once

#include "voxel_node.hpp"
#include "voxel_piece.hpp"

#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <toast/types.hpp>
#include <utility>
#include <vector>
#include <voxel/editor_events.hpp>
#include <voxel/palette.hpp>
#include <voxel/stamp.hpp>
#include <voxel/voxel_edit.hpp>

namespace voxel::procedural {

inline constexpr u64 k_preview_key = std::numeric_limits<u64>::max();
inline constexpr usize k_max_part_keys = 255;

[[nodiscard]]
inline auto brickFloor(glm::ivec3 voxel) noexcept -> glm::ivec3 {
	return {voxel.x >> 3, voxel.y >> 3, voxel.z >> 3};
}

struct Stamp {
	u64 id = 0;
	std::shared_ptr<const voxel::Volume> grid;
	voxel::LatticePlacement placement;
	voxel::PaletteRemapTable remap {};
	PieceKind kind = PieceKind::fill;
	voxel::WriteMode mode = voxel::WriteMode::replace;
	u8 match_id = 0;
	u64 key = 0;

	[[nodiscard]]
	VOXEL_API auto bounds() const noexcept -> voxel::EditBounds;

	[[nodiscard]]
	VOXEL_API auto sameAs(const Stamp& other) const noexcept -> bool;
};

struct Request {
	std::vector<Stamp> stamps;
	std::optional<Stamp> preview;
	std::vector<std::pair<glm::ivec3, u8>> buckets;
	std::shared_ptr<const voxel::Volume> base;
	const void* base_source = nullptr;
	bool projections = false;
	voxel::Palette palette;
	bool too_many_parts = false;
	std::optional<voxel::EditBounds> region;
};

struct Part {
	u64 key = 0;
	glm::ivec3 origin {0};
	std::unique_ptr<voxel::Volume> volume;
};

struct Result {
	std::vector<Part> parts;
	std::optional<voxel::EditBounds> region;
	std::vector<VoxelProjectionData> projections;
	bool has_projections = false;
	bool pool_exhausted = false;
	bool too_many_parts = false;
};

VOXEL_API void assignPartKeys(Request& request);

[[nodiscard]]
VOXEL_API auto compose(const Request& request) -> Result;

[[nodiscard]]
VOXEL_API auto changedRegion(const Request& before, const Request& after) -> std::optional<voxel::EditBounds>;

struct ApplyStats {
	bool parts_changed = false;
	u32 changed = 0;
	u32 grown = 0;
	u32 left_out = 0;
	u32 clipped = 0;
};

VOXEL_API auto
    applyFull(std::vector<VoxelPart>& parts, Result& result, bool slack, std::vector<std::unique_ptr<voxel::Volume>>& retired)
        -> ApplyStats;

VOXEL_API auto
    applyRegion(std::vector<VoxelPart>& parts, Result& result, bool slack, std::vector<std::unique_ptr<voxel::Volume>>& retired)
        -> ApplyStats;

}
