/**
 * @file palette.hpp
 * @author dario
 * @date 11/09/2026
 * @api VOXEL_API
 */

#pragma once

#include "voxel_constants.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <toast/types.hpp>
#include <vector>
#include <voxel/material/fracture_profile.hpp>
#include <voxel/material/hardness.hpp>
#include <voxel/material/material_defaults.hpp>

namespace voxel {

inline constexpr u32 k_max_physical_materials = 256;

inline constexpr u8 k_default_material = 0;

struct PaletteEntry {
	u8 albedo_r = 0;
	u8 albedo_g = 0;
	u8 albedo_b = 0;

	u8 roughness = 0;
	u8 metallic = 0;

	u8 reflectivity = 0;

	u8 emissive = 0;

	u8 material = k_default_material;

	u8 transforms_to = 0;

	u8 alpha = 255;

	u8 ior = 0;

	u8 detail_id = 0;

	u8 detail_scale = 0;

	u8 detail_albedo = 0;
	u8 detail_roughness = 0;
	u8 detail_bump = 0;
	u8 detail_tint_r = 255;
	u8 detail_tint_g = 255;
	u8 detail_tint_b = 255;
	std::array<u8, 13> reserved {};
	[[nodiscard]]
	constexpr auto operator==(const PaletteEntry&) const noexcept -> bool = default;
};

static_assert(sizeof(PaletteEntry) == 32, "a palette entry must be thirty two bytes - the shader indexes it that way");
static_assert(offsetof(PaletteEntry, detail_id) == 11, "detail_id sits in the top byte of word 2");
static_assert(offsetof(PaletteEntry, detail_tint_r) == 16, "the tint starts at word 4");

inline constexpr u32 k_default_detail_scale = 4;

[[nodiscard]]
constexpr auto isGlass(const PaletteEntry& entry) noexcept -> bool {
	return entry.alpha < 255;
}

inline constexpr f32 k_default_ior = 1.5f;
inline constexpr f32 k_max_ior = 1.0f + (255.0f / 100.0f);

[[nodiscard]]
constexpr auto iorOf(const PaletteEntry& entry) noexcept -> f32 {
	return entry.ior == 0 ? k_default_ior : 1.0f + (static_cast<f32>(entry.ior) / 100.0f);
}

[[nodiscard]]
inline auto iorByte(f32 ior) noexcept -> u8 {
	return static_cast<u8>(std::clamp(std::lround((ior - 1.0f) * 100.0f), 1L, 255L));
}

struct Palette {
	std::array<PaletteEntry, k_palette_size> entries {};

	f32 max_emissive = 1.0f;

	u32 revision = 0;
};

[[nodiscard]]
inline auto defaultPalette() -> const Palette& {
	static const Palette palette = [] {
		Palette out;
		for (u32 i = 1; i < k_palette_size; ++i) {
			out.entries[i].albedo_r = 160;
			out.entries[i].albedo_g = 160;
			out.entries[i].albedo_b = 160;
			out.entries[i].roughness = 200;
		}
		return out;
	}();
	return palette;
}

[[nodiscard]]
inline auto emissiveIntensity(const Palette& palette, u8 index) noexcept -> f32 {
	return static_cast<f32>(palette.entries[index].emissive) / 255.0f * palette.max_emissive;
}

inline constexpr u8 k_material_indestructible = 1u << 0;

inline constexpr u8 k_material_passable = 1u << 1;

inline constexpr u8 k_material_flammable = 1u << 2;

struct PhysicalMaterial {
	u16 density = static_cast<u16>(voxel::material_defaults::k_density);

	u8 flags = 0;

	voxel::Hardness hardness = voxel::material_defaults::k_hardness;
	voxel::FracturePattern fracture_pattern = voxel::material_defaults::k_fracture_pattern;
	voxel::PackedFractureProfile fracture_profile = voxel::material_defaults::k_fracture_profile;

	f32 toughness = voxel::material_defaults::k_toughness;

	f32 structural_strength = voxel::material_defaults::k_structural_strength;

	f32 static_friction = voxel::material_defaults::k_static_friction;
	f32 dynamic_friction = voxel::material_defaults::k_dynamic_friction;
	f32 restitution = voxel::material_defaults::k_restitution;
	f32 rolling_friction = voxel::material_defaults::k_rolling_friction;
	f32 spin_friction = voxel::material_defaults::k_spin_friction;

	f32 ignition_energy = 0.0f;
	f32 burn_rate = 0.0f;
	f32 fuel = 0.0f;

	[[nodiscard]]
	constexpr auto isIndestructible() const noexcept -> bool {
		return (flags & k_material_indestructible) != 0;
	}

	[[nodiscard]]
	constexpr auto breakableBy(voxel::Hardness max_hardness) const noexcept -> bool {
		return not isIndestructible() && voxel::canBreak(max_hardness, hardness);
	}

	[[nodiscard]]
	constexpr auto collides() const noexcept -> bool {
		return (flags & k_material_passable) == 0;
	}

	[[nodiscard]]
	constexpr auto isFlammable() const noexcept -> bool {
		return (flags & k_material_flammable) != 0;
	}
};

static_assert(sizeof(PhysicalMaterial) <= 64, "a physical material must fit in one cache line");

struct MaterialLibrary {
	std::vector<PhysicalMaterial> materials;
};

[[nodiscard]]
inline auto resolveMaterialIndex(const Palette& palette, const MaterialLibrary& library, u8 palette_index) noexcept -> u32 {
	const u8 material = palette.entries[palette_index].material;
	return material < library.materials.size() ? material : k_default_material;
}

[[nodiscard]]
inline auto densityTable(const Palette& palette, const MaterialLibrary& library) -> std::array<u32, k_palette_size> {
	std::array<u32, k_palette_size> out {};
	for (u32 i = 0; i < k_palette_size; ++i) {
		out[i] = library.materials[resolveMaterialIndex(palette, library, static_cast<u8>(i))].density;
	}
	return out;
}

[[nodiscard]]
inline auto massPerVoxel(const PhysicalMaterial& material, f32 voxel_size = k_voxel_size) noexcept -> f32 {
	return static_cast<f32>(material.density) * voxel_size * voxel_size * voxel_size;
}

enum class TableIssue : u8 {
	library_empty,
	library_too_large,
	zero_density,
	out_of_range,
	reserved_slot_used,
	unknown_material,
};

struct TableProblem {
	TableIssue issue = TableIssue::library_empty;
	u32 index = 0;

	[[nodiscard]]
	constexpr auto operator==(const TableProblem&) const noexcept -> bool = default;
};

[[nodiscard]]
inline auto validateLibrary(const MaterialLibrary& library) -> std::vector<TableProblem> {
	std::vector<TableProblem> out;
	if (library.materials.empty()) {
		out.push_back({TableIssue::library_empty, 0});
		return out;
	}
	if (library.materials.size() > k_max_physical_materials) {
		out.push_back({TableIssue::library_too_large, static_cast<u32>(library.materials.size())});
	}

	// !(x >= 0) also catches NaN
	const auto negative = [](f32 value) { return !(value >= 0.0f); };

	for (u32 i = 0; i < library.materials.size(); ++i) {
		const PhysicalMaterial& m = library.materials[i];
		if (m.density == 0) {
			out.push_back({TableIssue::zero_density, i});
		}
		if (negative(m.toughness) || negative(m.structural_strength) || negative(m.static_friction) || negative(m.dynamic_friction) ||
		    negative(m.rolling_friction) || negative(m.spin_friction) || negative(m.restitution) || m.restitution > 1.0f ||
		    negative(m.ignition_energy) || negative(m.burn_rate) || negative(m.fuel)) {
			out.push_back({TableIssue::out_of_range, i});
		}
	}
	return out;
}

[[nodiscard]]
inline auto validatePalette(const Palette& palette, const MaterialLibrary& library) -> std::vector<TableProblem> {
	std::vector<TableProblem> out;
	if (!(palette.entries[k_empty_palette_index] == PaletteEntry {})) {
		out.push_back({TableIssue::reserved_slot_used, k_empty_palette_index});
	}
	if (library.materials.empty()) {
		out.push_back({TableIssue::library_empty, 0});
		return out;
	}
	for (u32 i = 1; i < k_palette_size; ++i) {
		if (palette.entries[i].material >= library.materials.size()) {
			out.push_back({TableIssue::unknown_material, i});
		}
	}
	return out;
}

}
