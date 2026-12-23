/**
 * @file material_defaults.hpp
 * @author Xein
 * @date 12 Oct 2026
 * @api VOXEL_API
 */

#pragma once

#include "fracture_pattern.hpp"
#include "hardness.hpp"

#include <cstdint>
#include <toast/types.hpp>

namespace voxel::material_defaults {

inline constexpr f32 k_restitution = 0.1f;
inline constexpr f32 k_static_friction = 0.6f;
inline constexpr f32 k_dynamic_friction = 0.5f;

inline constexpr f32 k_rolling_friction = 0.01f;
inline constexpr f32 k_spin_friction = 0.005f;

inline constexpr f32 k_density = 2000.0f;
inline constexpr f32 k_toughness = 100.0f;
inline constexpr Hardness k_hardness = Hardness::medium;
inline constexpr FracturePattern k_fracture_pattern = FracturePattern::brittle;

inline constexpr f32 k_structural_strength = 1.0e6f;

inline constexpr f32 k_debris_share = 0.2f;
inline constexpr f32 k_fragment_share = 0.5f;
inline constexpr f32 k_fragment_threshold = 0.3f;
inline constexpr u32 k_fragment_max_parts = 4;
inline constexpr f32 k_shatter_threshold = 0.1f;
inline constexpr f32 k_shatter_cell_size = 0.5f;
inline constexpr f32 k_shatter_crack_cost = 1.0f;
inline constexpr f32 k_shatter_release = 0.3f;
inline constexpr f32 k_shatter_stretch = 3.0f;
inline constexpr f32 k_shatter_crumble = 0.5f;
inline constexpr f32 k_edge_noise = 0.25f;
inline constexpr f32 k_edge_lobes = 0.35f;
inline constexpr f32 k_edge_noise_scale = 4.0f;

}
