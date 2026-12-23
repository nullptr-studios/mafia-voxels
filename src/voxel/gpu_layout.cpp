#include "gpu_layout.hpp"

#include <algorithm>
#include <cassert>

namespace voxel::gpu {

namespace {

[[nodiscard]]
auto poolSlotsInUse(const BrickPool& pool) -> u32 {
	return std::min(pool.slotsInUse(), pool.capacity());
}

[[nodiscard]]
auto brickOfIndex(glm::uvec3 dims, u32 index) -> glm::uvec3 {
	return {index % dims.x, (index / dims.x) % dims.y, index / (dims.x * dims.y)};
}

void bump(TagDelta& delta, BrickTag tag, i32 by) {
	switch (tag) {
		case BrickTag::uniform: delta.uniform += by; break;
		case BrickTag::shared: delta.shared += by; break;
		case BrickTag::owned: delta.owned += by; break;
		case BrickTag::empty: break;
	}
}

void appendWords(PatchSection& section, std::span<const u32> destinations, std::span<const u32> source) {
	for (usize first = 0; first < destinations.size();) {
		usize end = first + 1;
		while (end < destinations.size() && destinations[end] == destinations[end - 1] + 1) {
			++end;
		}
		section.runs.push_back(
		    {.dst = destinations[first], .count = static_cast<u32>(end - first), .src = static_cast<u32>(section.words.size())}
		);
		for (usize i = first; i < end; ++i) {
			section.words.push_back(source[destinations[i]]);
		}
		first = end;
	}
}

template<typename Fill>
void appendSlots(PatchSection& section, std::span<const u32> slots, u32 words_per_slot, Fill&& fill) {
	for (usize first = 0; first < slots.size();) {
		usize end = first + 1;
		while (end < slots.size() && slots[end] == slots[end - 1] + 1) {
			++end;
		}
		const usize base = section.words.size();
		section.runs.push_back(
		    {.dst = slots[first] * words_per_slot,
				 .count = static_cast<u32>(end - first) * words_per_slot,
				 .src = static_cast<u32>(base)}
		);
		section.words.resize(base + ((end - first) * words_per_slot));
		for (usize i = first; i < end; ++i) {
			fill(slots[i], section.words.data() + base + ((i - first) * words_per_slot));
		}
		first = end;
	}
}

void sortUnique(std::vector<u32>& values) {
	std::ranges::sort(values);
	values.erase(std::ranges::unique(values).begin(), values.end());
}

using GlassTable = std::array<bool, k_palette_size>;

[[nodiscard]]
auto glassTable(const Palette& palette) -> GlassTable {
	GlassTable out {};
	for (u32 i = 1; i < k_palette_size; ++i) {
		out[i] = isGlass(palette.entries[i]);
	}
	return out;
}

[[nodiscard]]
auto brickHoldsGlass(const BrickPool& pool, BrickEntry entry, const GlassTable& glass) -> bool {
	if (entry.tag() == BrickTag::uniform) {
		return glass[entry.payload() & 0xFFu];
	}
	if (!entry.isPooled()) {
		return false;
	}
	const std::span<const u8, k_brick_material_bytes> bytes = pool.material(entry.payload());
	return std::ranges::any_of(bytes, [&glass](u8 index) { return glass[index]; });
}

void setGlassBit(std::vector<u32>& coarse, u32 glass_offset, u32 index, bool glass) {
	const u32 bit = 1u << (index % 32u);
	u32& word = coarse[glass_offset + (index / 32u)];
	word = glass ? (word | bit) : (word & ~bit);
}

}

auto paletteHasGlass(const Palette& palette) -> bool {
	return std::ranges::any_of(palette.entries, [](const PaletteEntry& entry) { return isGlass(entry); });
}

auto brickHasGlass(const BrickPool& pool, BrickEntry entry, const Palette& palette) -> bool {
	return brickHoldsGlass(pool, entry, glassTable(palette));
}

auto glassBricks(const PackedScene& scene, u32 record) -> std::vector<u32> {
	std::vector<u32> out;
	const VolumeRecord& volume = scene.records[record];
	if (volume.glass_offset == k_no_glass) {
		return out;
	}
	const u32 bricks = volume.brick_dims_x * volume.brick_dims_y * volume.brick_dims_z;
	const u32 words = glassWords(glm::uvec3(volume.brick_dims_x, volume.brick_dims_y, volume.brick_dims_z));
	for (u32 w = 0; w < words; ++w) {
		u32 bits = scene.coarse[volume.glass_offset + w];
		while (bits != 0) {
			const u32 index = (w * 32u) + static_cast<u32>(std::countr_zero(bits));
			if (index < bricks) {
				out.push_back(index);
			}
			bits &= bits - 1u;
		}
	}
	return out;
}

void packOccupancyWords(const BrickOccupancy& occupancy, u32* out) {
	std::array<u64, 8> sub {};
	for (u32 z = 0; z < k_brick_dim; ++z) {
		for (u32 y = 0; y < k_brick_dim; ++y) {
			const u64 row = (occupancy[z] >> (y * k_brick_dim)) & 0xFFull;
			const u32 s = ((y >> 2u) << 1u) | ((z >> 2u) << 2u);
			const u32 shift = (4u * (y & 3u)) + (16u * (z & 3u));
			sub[s] |= (row & 0xFull) << shift;
			sub[s | 1u] |= (row >> 4u) << shift;
		}
	}
	for (u32 s = 0; s < 8; ++s) {
		out[s * 2] = static_cast<u32>(sub[s]);
		out[(s * 2) + 1] = static_cast<u32>(sub[s] >> 32u);
	}
}

auto packedPoolSlots(const BrickPool& pool) -> uint32_t {
	return poolSlotsInUse(pool);
}

void packPoolInto(const BrickPool& pool, uint32_t slots, uint32_t* materials, uint32_t* occupancy) {
	ZoneScoped;
	assert(slots <= poolSlotsInUse(pool));
	for (uint32_t id = 0; id < slots; ++id) {
		// assumes little endian host
		const std::span<const uint8_t, k_brick_material_bytes> bytes = pool.material(id);
		std::memcpy(materials + (static_cast<size_t>(id) * k_material_words_per_brick), bytes.data(), k_brick_material_bytes);

		packOccupancyWords(pool.occupancy(id), occupancy + (static_cast<size_t>(id) * k_occupancy_words_per_brick));
	}
}

auto packPool(const BrickPool& pool) -> PackedPool {
	const uint32_t used = poolSlotsInUse(pool);

	PackedPool out;
	out.materials.resize(static_cast<size_t>(used) * k_material_words_per_brick);
	out.occupancy.resize(static_cast<size_t>(used) * k_occupancy_words_per_brick);
	packPoolInto(pool, used, out.materials.data(), out.occupancy.data());
	return out;
}

auto packLayout(std::span<const SceneVolume> volumes) -> SceneLayout {
	ZoneScoped;

	SceneLayout out;
	out.records.reserve(volumes.size());
	std::vector<const Palette*> packed_palettes;

	for (const SceneVolume& entry : volumes) {
		assert(entry.volume != nullptr && entry.palette != nullptr && "a scene volume needs a volume and a palette");
		const glm::uvec3 dims = entry.volume->brickDims();
		const glm::uvec3 coarse = coarseDims(dims);

		VolumeRecord record;
		record.brick_dims_x = dims.x;
		record.brick_dims_y = dims.y;
		record.brick_dims_z = dims.z;
		record.grid_offset = out.grid_words;
		record.coarse_dims_x = coarse.x;
		record.coarse_dims_y = coarse.y;
		record.coarse_dims_z = coarse.z;
		record.coarse_offset = out.coarse_words;

		out.grid_words += dims.x * dims.y * dims.z;
		out.coarse_words += ((coarse.x * coarse.y * coarse.z) + 31u) / 32u;
		if (paletteHasGlass(*entry.palette)) {
			record.glass_offset = out.coarse_words;
			out.coarse_words += glassWords(dims);
		}

		const auto found = std::find(packed_palettes.begin(), packed_palettes.end(), entry.palette);
		if (found != packed_palettes.end()) {
			record.palette_offset = static_cast<u32>(found - packed_palettes.begin()) * k_palette_size;
		} else {
			record.palette_offset = static_cast<u32>(packed_palettes.size()) * k_palette_size;
			const usize base = out.palettes.size();
			out.palettes.resize(base + k_palette_words);
			std::memcpy(out.palettes.data() + base, entry.palette->entries.data(), sizeof(PaletteEntry) * k_palette_size);
			packed_palettes.push_back(entry.palette);
		}
		record.max_emissive = entry.palette->max_emissive;
		const glm::ivec3 texture_origin = entry.volume->textureOrigin();
		record.texture_origin_x = texture_origin.x;
		record.texture_origin_y = texture_origin.y;
		record.texture_origin_z = texture_origin.z;

		out.records.push_back(record);
	}
	return out;
}

auto packScene(std::span<const SceneVolume> volumes) -> PackedScene {
	ZoneScoped;

	SceneLayout layout = packLayout(volumes);

	PackedScene out;
	out.records = std::move(layout.records);
	out.palettes = std::move(layout.palettes);
	out.grids.assign(layout.grid_words, 0u);
	out.coarse.assign(layout.coarse_words, 0u);

	for (usize i = 0; i < volumes.size(); ++i) {
		const Volume& volume = *volumes[i].volume;
		const VolumeRecord& record = out.records[i];
		const glm::uvec3 dims = volume.brickDims();
		const glm::uvec3 coarse = coarseDims(dims);
		const bool has_glass = record.glass_offset != k_no_glass && volume.pool() != nullptr;
		const GlassTable glass = has_glass ? glassTable(*volumes[i].palette) : GlassTable {};

		for (u32 z = 0; z < dims.z; ++z) {
			for (u32 y = 0; y < dims.y; ++y) {
				for (u32 x = 0; x < dims.x; ++x) {
					const BrickEntry brick_entry = volume.entryAt(glm::ivec3(x, y, z));
					const u32 index = gridIndex(dims, glm::uvec3(x, y, z));
					out.grids[record.grid_offset + index] = brick_entry.value;
					if (brick_entry.tag() == BrickTag::empty) {
						continue;
					}
					if (has_glass && brickHoldsGlass(*volume.pool(), brick_entry, glass)) {
						setGlassBit(out.coarse, record.glass_offset, index, true);
					}

					const u32 cell = gridIndex(coarse, glm::uvec3(x, y, z) / k_coarse_bricks);
					out.coarse[record.coarse_offset + (cell / 32u)] |= 1u << (cell % 32u);
				}
			}
		}
	}
	return out;
}

auto layoutMatches(const PackedScene& retained, const SceneLayout& layout) -> bool {
	return retained.records.size() == layout.records.size() &&
	       std::memcmp(retained.records.data(), layout.records.data(), layout.records.size() * sizeof(VolumeRecord)) == 0 &&
	       retained.palettes == layout.palettes && retained.grids.size() == layout.grid_words &&
	       retained.coarse.size() == layout.coarse_words;
}

auto computePatch(
    PackedScene& retained, uint32_t retained_pool_slots, const BrickPool& pool, std::span<const SceneVolume> volumes,
    std::span<const VolumeDirty> dirty, std::span<const uint32_t> appended, uint32_t first_new_palette_word,
    std::span<const uint32_t> rewritten
) -> ScenePatch {
	ZoneScoped;

	ScenePatch patch;
	patch.pool_slots = std::max(poolSlotsInUse(pool), retained_pool_slots);
	patch.tags.assign(volumes.size(), TagDelta {});

	std::vector<u32> slots;
	std::vector<u32> grid_words;
	std::vector<u32> coarse_words;
	std::vector<u32> cells;
	std::vector<u32> record_words;

	for (const u32 index : appended) {
		const Volume& volume = *volumes[index].volume;
		const VolumeRecord& record = retained.records[index];
		const glm::uvec3 dims(record.brick_dims_x, record.brick_dims_y, record.brick_dims_z);
		const glm::uvec3 coarse(record.coarse_dims_x, record.coarse_dims_y, record.coarse_dims_z);
		TagDelta& tags = patch.tags[index];
		const bool has_glass = record.glass_offset != k_no_glass;
		const GlassTable glass = has_glass ? glassTable(*volumes[index].palette) : GlassTable {};

		const u32 bricks = dims.x * dims.y * dims.z;
		for (u32 i = 0; i < bricks; ++i) {
			const BrickEntry entry = volume.entryAt(glm::ivec3(brickOfIndex(dims, i)));
			retained.grids[record.grid_offset + i] = entry.value;
			grid_words.push_back(record.grid_offset + i);
			bump(tags, entry.tag(), 1);
			if (entry.isPooled()) {
				slots.push_back(entry.payload());
			}
			if (entry.tag() != BrickTag::empty) {
				const u32 cell = gridIndex(coarse, brickOfIndex(dims, i) / k_coarse_bricks);
				retained.coarse[record.coarse_offset + (cell / 32u)] |= 1u << (cell % 32u);
			}
			if (has_glass) {
				setGlassBit(retained.coarse, record.glass_offset, i, brickHoldsGlass(pool, entry, glass));
			}
		}

		const u32 coarse_count = ((coarse.x * coarse.y * coarse.z) + 31u) / 32u;
		for (u32 i = 0; i < coarse_count; ++i) {
			coarse_words.push_back(record.coarse_offset + i);
		}
		if (has_glass) {
			for (u32 i = 0; i < glassWords(dims); ++i) {
				coarse_words.push_back(record.glass_offset + i);
			}
		}

		constexpr u32 k_record_words = sizeof(VolumeRecord) / sizeof(u32);
		for (u32 i = 0; i < k_record_words; ++i) {
			record_words.push_back((index * k_record_words) + i);
		}
	}

	for (const VolumeDirty& entry : dirty) {
		const Volume& volume = *volumes[entry.volume].volume;
		const VolumeRecord& record = retained.records[entry.volume];
		const glm::uvec3 dims(record.brick_dims_x, record.brick_dims_y, record.brick_dims_z);
		const glm::uvec3 coarse(record.coarse_dims_x, record.coarse_dims_y, record.coarse_dims_z);
		TagDelta& tags = patch.tags[entry.volume];
		const bool has_glass = record.glass_offset != k_no_glass;
		const GlassTable glass = has_glass ? glassTable(*volumes[entry.volume].palette) : GlassTable {};

		cells.clear();
		for (const u32 index : entry.bricks) {
			const glm::uvec3 brick = brickOfIndex(dims, index);
			const BrickEntry now = volume.entryAt(glm::ivec3(brick));

			if (has_glass) {
				const u32 word_index = record.glass_offset + (index / 32u);
				const u32 before = retained.coarse[word_index];
				setGlassBit(retained.coarse, record.glass_offset, index, brickHoldsGlass(pool, now, glass));
				if (retained.coarse[word_index] != before) {
					coarse_words.push_back(word_index);
				}
			}

			u32& word = retained.grids[record.grid_offset + index];
			if (word != now.value) {
				bump(tags, BrickEntry {word}.tag(), -1);
				bump(tags, now.tag(), 1);
				word = now.value;
				grid_words.push_back(record.grid_offset + index);
			}

			if (now.isPooled()) {
				slots.push_back(now.payload());
			}
			cells.push_back(gridIndex(coarse, brick / k_coarse_bricks));
		}

		sortUnique(cells);
		for (const u32 cell : cells) {
			const glm::uvec3 first = brickOfIndex(coarse, cell) * k_coarse_bricks;
			const glm::uvec3 last = glm::min(first + k_coarse_bricks, dims);

			bool occupied = false;
			for (u32 z = first.z; z < last.z && !occupied; ++z) {
				for (u32 y = first.y; y < last.y && !occupied; ++y) {
					for (u32 x = first.x; x < last.x && !occupied; ++x) {
						occupied = volume.entryAt(glm::ivec3(x, y, z)).tag() != BrickTag::empty;
					}
				}
			}

			const u32 word_index = record.coarse_offset + (cell / 32u);
			const u32 bit = 1u << (cell % 32u);
			if (((retained.coarse[word_index] & bit) != 0) != occupied) {
				retained.coarse[word_index] ^= bit;
				coarse_words.push_back(word_index);
			}
		}
	}

	constexpr uint32_t k_record_words = sizeof(VolumeRecord) / sizeof(uint32_t);
	for (const uint32_t index : rewritten) {
		for (uint32_t i = 0; i < k_record_words; ++i) {
			record_words.push_back((index * k_record_words) + i);
		}
	}

	sortUnique(grid_words);
	sortUnique(coarse_words);
	sortUnique(slots);
	appendWords(patch.grids, grid_words, retained.grids);
	appendWords(patch.coarse, coarse_words, retained.coarse);

	if (!record_words.empty()) {
		std::vector<u32> records(retained.records.size() * (sizeof(VolumeRecord) / sizeof(u32)));
		std::memcpy(records.data(), retained.records.data(), records.size() * sizeof(u32));
		appendWords(patch.records, record_words, records);
	}

	std::vector<u32> palette_words;
	for (u32 i = first_new_palette_word; i < retained.palettes.size(); ++i) {
		palette_words.push_back(i);
	}
	appendWords(patch.palettes, palette_words, retained.palettes);

	patch.grid_words = static_cast<u32>(retained.grids.size());
	patch.coarse_words = static_cast<u32>(retained.coarse.size());
	patch.palette_words = static_cast<u32>(retained.palettes.size());
	patch.record_count = static_cast<u32>(retained.records.size());

	appendSlots(patch.materials, slots, k_material_words_per_brick, [&pool](u32 slot, u32* out) {
		assert(pool.isValid(slot));
		std::memcpy(out, pool.material(slot).data(), k_brick_material_bytes);
	});
	appendSlots(patch.occupancy, slots, k_occupancy_words_per_brick, [&pool](u32 slot, u32* out) {
		assert(pool.isValid(slot));
		packOccupancyWords(pool.occupancy(slot), out);
	});
	return patch;
}

void applyPatch(PackedPool& pool, PackedScene& scene, const ScenePatch& patch) {
	pool.materials.resize(static_cast<usize>(patch.pool_slots) * k_material_words_per_brick, 0u);
	pool.occupancy.resize(static_cast<usize>(patch.pool_slots) * k_occupancy_words_per_brick, 0u);

	const auto apply = [](std::vector<u32>& destination, const PatchSection& section) {
		for (const PatchRun& run : section.runs) {
			assert(static_cast<usize>(run.dst) + run.count <= destination.size());
			std::copy_n(section.words.begin() + run.src, run.count, destination.begin() + run.dst);
		}
	};
	scene.grids.resize(std::max<usize>(scene.grids.size(), patch.grid_words), 0u);
	scene.coarse.resize(std::max<usize>(scene.coarse.size(), patch.coarse_words), 0u);
	scene.palettes.resize(std::max<usize>(scene.palettes.size(), patch.palette_words), 0u);
	scene.records.resize(std::max<usize>(scene.records.size(), patch.record_count));

	apply(pool.materials, patch.materials);
	apply(pool.occupancy, patch.occupancy);
	apply(scene.grids, patch.grids);
	apply(scene.coarse, patch.coarse);
	apply(scene.palettes, patch.palettes);

	std::vector<u32> records(scene.records.size() * (sizeof(VolumeRecord) / sizeof(u32)));
	std::memcpy(records.data(), scene.records.data(), records.size() * sizeof(u32));
	apply(records, patch.records);
	std::memcpy(scene.records.data(), records.data(), records.size() * sizeof(u32));
}

auto patchWords(const ScenePatch& patch) -> usize {
	return patch.materials.words.size() + patch.occupancy.words.size() + patch.grids.words.size() + patch.coarse.words.size() +
	       patch.palettes.words.size() + patch.records.words.size();
}

auto sampleMaterial(const PackedPool& pool, const PackedScene& scene, u32 volume, glm::ivec3 voxel) -> u8 {
	const VolumeRecord& record = scene.records[volume];
	const glm::ivec3 dims(record.brick_dims_x, record.brick_dims_y, record.brick_dims_z);
	if (glm::any(glm::lessThan(voxel, glm::ivec3(0))) ||
	    glm::any(glm::greaterThanEqual(voxel, dims * static_cast<i32>(k_brick_dim)))) {
		return k_empty_palette_index;
	}

	const glm::uvec3 brick = glm::uvec3(voxel) >> 3u;
	const glm::uvec3 local = glm::uvec3(voxel) & 7u;
	const u32 value = scene.grids[record.grid_offset + gridIndex(glm::uvec3(dims), brick)];

	const u32 tag = value & 3u;
	const u32 payload = value >> k_brick_tag_bits;
	if (tag == static_cast<u32>(BrickTag::empty)) {
		return k_empty_palette_index;
	}
	if (tag == static_cast<u32>(BrickTag::uniform)) {
		return static_cast<u8>(payload);
	}

	const u32 index = local.x + (local.y * k_brick_dim) + (local.z * k_brick_dim * k_brick_dim);
	const u32 word = pool.materials[(static_cast<usize>(payload) * k_material_words_per_brick) + (index / 4u)];
	return static_cast<u8>((word >> (8u * (index % 4u))) & 0xFFu);
}

auto sampleSolid(const PackedPool& pool, const PackedScene& scene, u32 volume, glm::ivec3 voxel) -> bool {
	const VolumeRecord& record = scene.records[volume];
	const glm::ivec3 dims(record.brick_dims_x, record.brick_dims_y, record.brick_dims_z);
	if (glm::any(glm::lessThan(voxel, glm::ivec3(0))) ||
	    glm::any(glm::greaterThanEqual(voxel, dims * static_cast<i32>(k_brick_dim)))) {
		return false;
	}

	const glm::uvec3 brick = glm::uvec3(voxel) >> 3u;
	const glm::uvec3 local = glm::uvec3(voxel) & 7u;
	const u32 value = scene.grids[record.grid_offset + gridIndex(glm::uvec3(dims), brick)];

	const u32 tag = value & 3u;
	if (tag == static_cast<u32>(BrickTag::empty)) {
		return false;
	}
	if (tag == static_cast<u32>(BrickTag::uniform)) {
		return true;    // uniform is full
	}

	return ((pooledSubBrick(pool, value >> k_brick_tag_bits, local) >> subBrickBit(local)) & 1ull) != 0;
}

auto pooledSubBrick(const PackedPool& pool, u32 slot, glm::uvec3 local) -> u64 {
	const u32 sub = (local.x >> 2u) | ((local.y >> 2u) << 1u) | ((local.z >> 2u) << 2u);
	const usize base = (static_cast<usize>(slot) * k_occupancy_words_per_brick) + (sub * 2u);
	return static_cast<u64>(pool.occupancy[base]) | (static_cast<u64>(pool.occupancy[base + 1]) << 32u);
}

auto sampleCoarse(const PackedScene& scene, u32 volume, glm::ivec3 cell) -> bool {
	const VolumeRecord& record = scene.records[volume];
	const glm::ivec3 dims(record.coarse_dims_x, record.coarse_dims_y, record.coarse_dims_z);
	if (glm::any(glm::lessThan(cell, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(cell, dims))) {
		return false;
	}

	const u32 index = gridIndex(glm::uvec3(dims), glm::uvec3(cell));
	return ((scene.coarse[record.coarse_offset + (index / 32u)] >> (index % 32u)) & 1u) != 0;
}

auto samplePaletteEntry(const PackedScene& scene, u32 volume, u8 index) -> PaletteEntry {
	PaletteEntry out;
	const usize base = (static_cast<usize>(scene.records[volume].palette_offset) + index) * k_palette_entry_words;
	std::memcpy(&out, scene.palettes.data() + base, sizeof(PaletteEntry));
	return out;
}

}
