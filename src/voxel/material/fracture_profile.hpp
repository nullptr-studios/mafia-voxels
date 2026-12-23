/**
 * @file fracture_profile.hpp
 * @author Xein
 * @date 18 Oct 2026
 * @api VOXEL_API
 */

#pragma once

#include "material_defaults.hpp"

#include <algorithm>
#include <cstdint>
#include <toast/types.hpp>

namespace voxel {

struct FractureValues {
	f32 debris_share = material_defaults::k_debris_share;
	f32 fragment_share = material_defaults::k_fragment_share;

	f32 fragment_threshold = material_defaults::k_fragment_threshold;
	u32 fragment_max_parts = material_defaults::k_fragment_max_parts;

	f32 shatter_threshold = material_defaults::k_shatter_threshold;
	f32 shatter_cell_size = material_defaults::k_shatter_cell_size;
	f32 shatter_crack_cost = material_defaults::k_shatter_crack_cost;
	f32 shatter_release = material_defaults::k_shatter_release;
	f32 shatter_stretch = material_defaults::k_shatter_stretch;
	f32 shatter_crumble = material_defaults::k_shatter_crumble;

	f32 edge_noise = material_defaults::k_edge_noise;
	f32 edge_lobes = material_defaults::k_edge_lobes;
	f32 edge_noise_scale = material_defaults::k_edge_noise_scale;
};

namespace detail {

[[nodiscard]]
constexpr auto quantize(f32 value, f32 steps_per_unit, f32 max_steps) -> f32 {
	if (not(value > 0.0f)) {
		return 0.0f;
	}
	const f32 steps = (value * steps_per_unit) + 0.5f;
	return steps >= max_steps ? max_steps : static_cast<f32>(static_cast<u32>(steps));
}

}

struct PackedFractureProfile {
	u16 fragment_threshold = 0;
	u16 shatter_threshold = 0;
	u8 debris_share = 0;
	u8 fragment_share = 0;
	u8 edge_noise = 0;
	u8 edge_lobes = 0;
	u8 shatter_release = 0;
	u8 shatter_crumble = 0;
	u8 edge_noise_scale = 0;
	u8 shatter_crack_cost = 0;
	u8 shatter_stretch = 0;
	u8 shatter_cell_size = 0;
	u8 fragment_max_parts = 0;

	[[nodiscard]]
	static constexpr auto pack(const FractureValues& v) -> PackedFractureProfile {
		return PackedFractureProfile {
		  .fragment_threshold = static_cast<u16>(detail::quantize(v.fragment_threshold, 1000.0f, 65535.0f)),
		  .shatter_threshold = static_cast<u16>(detail::quantize(v.shatter_threshold, 1000.0f, 65535.0f)),
		  .debris_share = static_cast<u8>(detail::quantize(v.debris_share, 255.0f, 255.0f)),
		  .fragment_share = static_cast<u8>(detail::quantize(v.fragment_share, 255.0f, 255.0f)),
		  .edge_noise = static_cast<u8>(detail::quantize(v.edge_noise, 255.0f, 255.0f)),
		  .edge_lobes = static_cast<u8>(detail::quantize(v.edge_lobes, 255.0f, 255.0f)),
		  .shatter_release = static_cast<u8>(detail::quantize(v.shatter_release, 255.0f, 255.0f)),
		  .shatter_crumble = static_cast<u8>(detail::quantize(v.shatter_crumble, 255.0f, 255.0f)),
		  .edge_noise_scale = static_cast<u8>(detail::quantize(v.edge_noise_scale, 4.0f, 255.0f)),
		  .shatter_crack_cost = static_cast<u8>(detail::quantize(v.shatter_crack_cost, 64.0f, 255.0f)),
		  .shatter_stretch = static_cast<u8>(detail::quantize(v.shatter_stretch, 16.0f, 255.0f)),
		  .shatter_cell_size = static_cast<u8>(detail::quantize(v.shatter_cell_size, 100.0f, 255.0f)),
		  .fragment_max_parts = static_cast<u8>(std::min<u32>(v.fragment_max_parts, 255u)),
		};
	}

	[[nodiscard]]
	constexpr auto unpack() const -> FractureValues {
		return FractureValues {
		  .debris_share = static_cast<f32>(debris_share) / 255.0f,
		  .fragment_share = static_cast<f32>(fragment_share) / 255.0f,
		  .fragment_threshold = static_cast<f32>(fragment_threshold) / 1000.0f,
		  .fragment_max_parts = fragment_max_parts,
		  .shatter_threshold = static_cast<f32>(shatter_threshold) / 1000.0f,
		  .shatter_cell_size = static_cast<f32>(shatter_cell_size) / 100.0f,
		  .shatter_crack_cost = static_cast<f32>(shatter_crack_cost) / 64.0f,
		  .shatter_release = static_cast<f32>(shatter_release) / 255.0f,
		  .shatter_stretch = static_cast<f32>(shatter_stretch) / 16.0f,
		  .shatter_crumble = static_cast<f32>(shatter_crumble) / 255.0f,
		  .edge_noise = static_cast<f32>(edge_noise) / 255.0f,
		  .edge_lobes = static_cast<f32>(edge_lobes) / 255.0f,
		  .edge_noise_scale = static_cast<f32>(edge_noise_scale) / 4.0f,
		};
	}
};

namespace material_defaults {
inline constexpr PackedFractureProfile k_fracture_profile = PackedFractureProfile::pack(FractureValues {});
}

}
