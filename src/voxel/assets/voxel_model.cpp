#include "voxel/assets/voxel_model.hpp"

namespace voxel {

using voxel::BrickEntry;
using voxel::BrickPool;
using voxel::BrickTag;
using voxel::k_brick_material_bytes;
using voxel::Volume;

VoxelModel::VoxelModel(const std::vector<u8>& data) {
	ZoneScoped;
	using _detail::VoxelFileHeader;

	const auto fail = [](const std::string& what) { return std::runtime_error(".tvox: " + what); };

	if (data.size() < sizeof(VoxelFileHeader)) {
		throw fail("truncated header");
	}
	VoxelFileHeader header;
	std::memcpy(&header, data.data(), sizeof(VoxelFileHeader));
	if (header.magic != VoxelFileHeader {}.magic) {
		throw fail("not a .tvox file");
	}
	if (header.version != _detail::voxel_format_version) {
		throw fail(
		    "version " + std::to_string(header.version) + " is not supported (this build reads " +
		    std::to_string(_detail::voxel_format_version) + " only); reimport the source model"
		);
	}
	if (header.dim_x == 0 || header.dim_y == 0 || header.dim_z == 0) {
		throw fail("a volume must be at least one brick along every axis");
	}

	m_brick_dims = glm::uvec3(header.dim_x, header.dim_y, header.dim_z);
	const usize slots = static_cast<usize>(header.dim_x) * header.dim_y * header.dim_z;

	usize offset = sizeof(VoxelFileHeader);
	const auto require = [&](usize bytes) {
		if (data.size() - offset < bytes) {
			throw fail("truncated body");
		}
	};

	require(sizeof(u64) + sizeof(u32));
	std::memcpy(&m_palette_uid, data.data() + offset, sizeof(u64));
	offset += sizeof(u64);
	u32 stored = 0;
	std::memcpy(&stored, data.data() + offset, sizeof(u32));
	offset += sizeof(u32);

	require(slots * sizeof(BrickEntry));
	m_grid.resize(slots);
	std::memcpy(m_grid.data(), data.data() + offset, slots * sizeof(BrickEntry));
	offset += slots * sizeof(BrickEntry);

	const usize brick_bytes = static_cast<usize>(stored) * k_brick_material_bytes;
	require(brick_bytes);
	m_bricks.assign(data.begin() + static_cast<isize>(offset), data.begin() + static_cast<isize>(offset + brick_bytes));
	offset += brick_bytes;

	if (offset != data.size()) {
		throw fail("trailing bytes after the last brick");
	}

	u32 next = 0;
	for (usize i = 0; i < slots; ++i) {
		const BrickEntry entry = m_grid[i];
		const std::string where = "slot " + std::to_string(i) + ": ";
		switch (entry.tag()) {
			case BrickTag::empty:
				if (entry.payload() != 0) {
					throw fail(where + "an empty entry carries no payload");
				}
				break;
			case BrickTag::uniform:
				if (entry.payload() == 0 || entry.payload() > 255) {
					throw fail(where + "a uniform entry needs a material from 1 to 255");
				}
				break;
			case BrickTag::owned:
				if (entry.payload() != next) {
					throw fail(where + "stored bricks must each be referenced once, in file order");
				}
				++next;
				break;
			default: throw fail(where + "shared entries are a runtime state and cannot appear in a file");
		}
	}
	if (next < stored) {
		throw fail(std::to_string(stored - next) + " stored bricks are never referenced");
	}
	if (next > stored) {
		throw fail("the grid references more bricks than the file stores");
	}

	for (u32 b = 0; b < stored; ++b) {
		const u8* begin = m_bricks.data() + (static_cast<usize>(b) * k_brick_material_bytes);
		const u8 first = begin[0];
		if (std::all_of(begin, begin + k_brick_material_bytes, [first](u8 value) { return value == first; })) {
			throw fail("brick " + std::to_string(b) + " holds a single material and must be stored as an empty or uniform entry");
		}
	}
}

auto VoxelModel::capture(const Volume& volume, u64 palette_uid) -> std::unique_ptr<VoxelModel> {
	ZoneScoped;

	const glm::uvec3 dims = volume.brickDims();
	if (dims.x == 0 || dims.y == 0 || dims.z == 0 || dims.x > 0xFFFFu || dims.y > 0xFFFFu || dims.z > 0xFFFFu) {
		throw std::runtime_error(".tvox: a volume must be 1 to 65535 bricks along every axis to be saved");
	}

	std::unique_ptr<VoxelModel> out(new VoxelModel());
	out->m_brick_dims = dims;
	out->m_palette_uid = palette_uid;
	out->m_grid.reserve(volume.brickCount());

	u32 stored = 0;
	for (i32 z = 0; std::cmp_less(z, dims.z); ++z) {
		for (i32 y = 0; std::cmp_less(y, dims.y); ++y) {
			for (i32 x = 0; std::cmp_less(x, dims.x); ++x) {
				const BrickEntry entry = volume.entryAt(glm::ivec3(x, y, z));
				if (!entry.isPooled()) {
					out->m_grid.push_back(entry);
					continue;
				}

				const std::span<const u8, k_brick_material_bytes> bytes = volume.pool()->material(entry.payload());
				const u8 first = bytes[0];
				if (std::all_of(bytes.begin(), bytes.end(), [first](u8 value) { return value == first; })) {
					out->m_grid.push_back(first == 0 ? BrickEntry {} : BrickEntry::make(BrickTag::uniform, first));
					continue;
				}

				out->m_grid.push_back(BrickEntry::make(BrickTag::owned, stored++));
				out->m_bricks.insert(out->m_bricks.end(), bytes.begin(), bytes.end());
			}
		}
	}
	return out;
}

auto VoxelModel::instantiate(BrickPool& pool) const -> std::optional<Volume> {
	ZoneScoped;

	Volume volume(pool, m_brick_dims);
	usize slot = 0;
	for (i32 z = 0; std::cmp_less(z, m_brick_dims.z); ++z) {
		for (i32 y = 0; std::cmp_less(y, m_brick_dims.y); ++y) {
			for (i32 x = 0; std::cmp_less(x, m_brick_dims.x); ++x, ++slot) {
				const glm::ivec3 brick(x, y, z);
				const BrickEntry entry = m_grid[slot];
				switch (entry.tag()) {
					case BrickTag::uniform: volume.setBrickUniform(brick, static_cast<u8>(entry.payload())); break;
					case BrickTag::owned: {
						const std::span<const u8, k_brick_material_bytes> bytes(
						    m_bricks.data() + (static_cast<usize>(entry.payload()) * k_brick_material_bytes), k_brick_material_bytes
						);
						if (!volume.setBrickMaterial(brick, bytes)) {
							return std::nullopt;
						}
						break;
					}
					default: break;
				}
			}
		}
	}
	return {std::move(volume)};
}

void VoxelModel::reload(std::vector<u8> data) {
	VoxelModel fresh(data);
	m_brick_dims = fresh.m_brick_dims;
	m_palette_uid = fresh.m_palette_uid;
	m_grid = std::move(fresh.m_grid);
	m_bricks = std::move(fresh.m_bricks);
}

auto VoxelModel::solidVoxelCount() const -> u32 {
	u32 total = 0;
	for (const BrickEntry& entry : m_grid) {
		if (entry.tag() == BrickTag::uniform) {
			total += voxel::k_brick_voxel_count;
		}
	}
	for (u8 value : m_bricks) {
		total += value != voxel::k_empty_palette_index ? 1u : 0u;
	}
	return total;
}

auto VoxelModel::materialAt(glm::uvec3 voxel) const noexcept -> u8 {
	const glm::uvec3 brick_dim(voxel::k_brick_dim);
	const glm::uvec3 brick = voxel / brick_dim;
	if (brick.x >= m_brick_dims.x || brick.y >= m_brick_dims.y || brick.z >= m_brick_dims.z) {
		return voxel::k_empty_palette_index;
	}

	const usize slot =
	    brick.x + (static_cast<usize>(brick.y) * m_brick_dims.x) + (static_cast<usize>(brick.z) * m_brick_dims.x * m_brick_dims.y);
	const BrickEntry entry = m_grid[slot];
	switch (entry.tag()) {
		case BrickTag::uniform: return static_cast<u8>(entry.payload());
		case BrickTag::owned: {
			const glm::uvec3 local = voxel - (brick * brick_dim);
			const usize index = local.x + (static_cast<usize>(local.y) * voxel::k_brick_dim) +
			                    (static_cast<usize>(local.z) * voxel::k_brick_dim * voxel::k_brick_dim);
			return m_bricks[(static_cast<usize>(entry.payload()) * k_brick_material_bytes) + index];
		}
		default: return voxel::k_empty_palette_index;
	}
}

auto VoxelModel::serialize(assets::SaveMode /*mode*/) const -> std::vector<u8> {
	ZoneScoped;

	_detail::VoxelFileHeader header;
	header.dim_x = static_cast<u16>(m_brick_dims.x);
	header.dim_y = static_cast<u16>(m_brick_dims.y);
	header.dim_z = static_cast<u16>(m_brick_dims.z);
	const u32 stored = storedBrickCount();

	std::vector<u8> out(
	    sizeof(header) + sizeof(m_palette_uid) + sizeof(stored) + (m_grid.size() * sizeof(BrickEntry)) + m_bricks.size()
	);
	usize offset = 0;
	const auto put = [&](const void* source, usize bytes) {
		if (bytes != 0) {
			std::memcpy(out.data() + offset, source, bytes);
			offset += bytes;
		}
	};
	put(&header, sizeof(header));
	put(&m_palette_uid, sizeof(m_palette_uid));
	put(&stored, sizeof(stored));
	put(m_grid.data(), m_grid.size() * sizeof(BrickEntry));
	put(m_bricks.data(), m_bricks.size());
	return out;
}

}
