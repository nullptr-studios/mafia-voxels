/**
 * @file voxel_model.hpp
 * @author dario
 * @date 11/09/2026
 */

#pragma once

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <string_view>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <toast/types.hpp>
#include <vector>
#include <voxel/brick_pool.hpp>
#include <voxel/voxel_constants.hpp>
#include <voxel/voxel_volume.hpp>

namespace voxel {

namespace _detail {

inline constexpr u16 voxel_format_version = 1;

struct VoxelFileHeader {
	std::array<u8, 6> magic = {'T', 'V', 'O', 'X', '\0', '\0'};
	u16 version = voxel_format_version;
	u16 dim_x = 0;
	u16 dim_y = 0;
	u16 dim_z = 0;
	u16 reserved = 0;
};

static_assert(sizeof(VoxelFileHeader) == 16, "the .tvox header must stay sixteen bytes");
static_assert(VoxelFileHeader {}.version == voxel_format_version, "the header must default from the version constant");

}

class [[ToastAsset(
    Extension(".tvox"), Sources(".vox"), Loader(raw), Reload(in_place), Name("Voxel Model"), Icon("boxes"), Color("Magenta"),
    Category("Visual"), Thumbnail, Chip("VOX"), ReadOnly
)]] VOXEL_API VoxelModel : public assets::Asset,
                           public assets::ISaveable {
public:
	struct [[ToastStruct]] ImportSettings {
		[[Reflect, Name("Create Subfolder"), Tooltip("Puts the outputs in a folder named like the file")]]
		bool create_subfolder = true;

		[[Reflect, Name("Import Palette"),
		  Tooltip("Writes the palette of the file the first time, a reimport keeps your material assignments")]]
		bool import_palette = true;

		[[Reflect, Name("Generate Prefab"), Tooltip("Writes the scene of the file as a .tnode")]]
		bool generate_prefab = true;
	};

	static auto import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult;

	static auto thumbnail(assets::ThumbnailContext& ctx) -> bool;

	static auto load(std::vector<u8> bytes) -> std::unique_ptr<VoxelModel> {
		return std::unique_ptr<VoxelModel>(new VoxelModel(bytes));
	}

	explicit VoxelModel(const std::vector<u8>& data);

	[[nodiscard]]
	static auto capture(const voxel::Volume& volume, u64 palette_uid) -> std::unique_ptr<VoxelModel>;

	[[nodiscard]]
	auto instantiate(voxel::BrickPool& pool) const -> std::optional<voxel::Volume>;

	void reload(std::vector<u8> data);

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "voxel_model";
	}

	[[nodiscard]]
	auto serialize(assets::SaveMode mode) const -> std::vector<u8> override;

	[[nodiscard]]
	auto brickDims() const noexcept -> glm::uvec3 {
		return m_brick_dims;
	}

	[[nodiscard]]
	auto paletteUid() const noexcept -> u64 {
		return m_palette_uid;
	}

	[[nodiscard]]
	auto storedBrickCount() const noexcept -> u32 {
		return static_cast<u32>(m_bricks.size() / voxel::k_brick_material_bytes);
	}

	[[nodiscard]]
	auto solidVoxelCount() const -> u32;

	[[nodiscard]]
	auto materialAt(glm::uvec3 voxel) const noexcept -> u8;

private:
	VoxelModel() = default;

	glm::uvec3 m_brick_dims {0};
	u64 m_palette_uid = 0;

	std::vector<voxel::BrickEntry> m_grid;

	std::vector<u8> m_bricks;
};

}
