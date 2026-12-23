/**
 * @file voxel_palette.hpp
 * @author dario
 * @date 11/09/2026
 */

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <toast/types.hpp>
#include <vector>
#include <voxel/palette.hpp>

namespace voxel {

inline constexpr u32 k_palette_material_slots = voxel::k_max_physical_materials;

struct VoxelMaterialSlot {
	std::string name;

	u64 physics_uid = 0;
	u64 destruction_uid = 0;

	u64 impact_sound = 0;
	std::array<u8, 3> dust_colour {128, 128, 128};
	std::string tag;

	[[nodiscard]]
	auto operator==(const VoxelMaterialSlot&) const -> bool = default;
};

using VoxelMaterialSlots = std::array<VoxelMaterialSlot, k_palette_material_slots>;

class [[ToastAsset(
    Extension(".tpal"), Loader(toml), Reload(in_place), Name("Voxel Palette"), Icon("brush"), Color("Magenta"),
    Category("Visual"), Creatable, Editor("palette"), Chip("V PAL")
)]] VOXEL_API VoxelPalette : public assets::Asset,
                             public assets::ISaveable {
public:
	static auto load(const toml::table& table) -> std::unique_ptr<VoxelPalette> { return fromToml(table); }

	static auto create() -> std::vector<u8>;

	void reload(std::vector<u8> bytes);

	VoxelPalette(voxel::Palette palette, VoxelMaterialSlots slots, std::vector<u8> defaulted);

	[[nodiscard]]
	static auto fromToml(const toml::table& table) -> std::unique_ptr<VoxelPalette>;

	void reload(const toml::table& table);

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "voxel_palette";
	}

	[[nodiscard]]
	auto serialize(assets::SaveMode mode) const -> std::vector<u8> override;

	[[nodiscard]]
	auto palette() const noexcept -> const voxel::Palette& {
		return m_palette;
	}

	[[nodiscard]]
	auto slots() const noexcept -> const VoxelMaterialSlots& {
		return m_slots;
	}

	[[nodiscard]]
	auto materialLibrary() const -> const voxel::MaterialLibrary&;

	[[nodiscard]]
	auto defaultedEntries() const noexcept -> const std::vector<u8>& {
		return m_defaulted;
	}

private:
	struct Parsed {
		voxel::Palette palette;
		VoxelMaterialSlots slots;
		std::vector<u8> defaulted;
	};

	[[nodiscard]]
	static auto parseToml(const toml::table& table) -> Parsed;

	voxel::Palette m_palette;
	VoxelMaterialSlots m_slots;
	std::vector<u8> m_defaulted;

	mutable voxel::MaterialLibrary m_library;
};

}
