/**
 * @file shadow_constants.hpp
 * @author Xein
 * @date 30 Nov 2026
 */

#pragma once

#include <algorithm>
#include <cstdint>

namespace renderer::shadows {

inline constexpr uint32_t k_cascade_count = 4;

inline constexpr uint32_t k_cascade_resolution = 1024;

inline constexpr float k_shadow_distance = 150.0f;

inline constexpr float k_cascade_split_lambda = 0.75f;

inline constexpr float k_cascade_receiver_depth_radii = 4.0f;

inline constexpr uint32_t k_max_spot_shadows = 32;
inline constexpr uint32_t k_max_point_shadows = 32;

inline constexpr uint32_t k_default_spot_shadows = 8;
inline constexpr uint32_t k_default_point_shadows = 6;

inline constexpr uint32_t k_cube_faces = 6;

inline constexpr uint32_t k_punctual_resolution = 512;

inline constexpr uint32_t k_min_punctual_resolution = 64;

inline constexpr float k_punctual_full_resolution_ranges = 4.0f;

inline constexpr float k_cascade_padding = 0.15f;

auto cascadeResolution() -> uint32_t;
auto punctualResolution() -> uint32_t;
auto shadowDistance() -> float;

void setCascadeResolution(uint32_t resolution);
void setPunctualResolution(uint32_t resolution);
void setShadowDistance(float distance);

auto spotShadowSlots() -> uint32_t;
auto pointShadowSlots() -> uint32_t;
void setSpotShadowSlots(uint32_t slots);
void setPointShadowSlots(uint32_t slots);

auto spotShadowBudget() -> uint32_t;
auto pointShadowBudget() -> uint32_t;
auto punctualFullResolutionRanges() -> float;
auto cascadeSplitLambda() -> float;
auto cascadePadding() -> float;
auto cascadeReceiverDepthRadii() -> float;
auto staticCasterCache() -> bool;
VOXEL_API auto voxelMeshShadows() -> bool;
VOXEL_API auto casterTolerance() -> float;

VOXEL_API void setSpotShadowBudget(uint32_t lights);
VOXEL_API void setPointShadowBudget(uint32_t lights);
VOXEL_API void setPunctualFullResolutionRanges(float ranges);
VOXEL_API void setCascadeSplitLambda(float lambda);
VOXEL_API void setCascadePadding(float padding);
VOXEL_API void setCascadeReceiverDepthRadii(float radii);
VOXEL_API void setStaticCasterCache(bool enabled);
VOXEL_API void setCasterTolerance(float meters);
VOXEL_API void setVoxelMeshShadows(bool enabled);

[[nodiscard]]
inline auto punctualShadowResolution(float camera_distance, float light_range, float resolution_scale) -> uint32_t {
	const uint32_t full_resolution = punctualResolution();
	const float reach = punctualFullResolutionRanges() * std::max(light_range, 0.0f);
	const float coverage = camera_distance > reach ? reach / camera_distance : 1.0f;

	const float scale = std::clamp(resolution_scale, 0.0f, 1.0f);
	const float target = static_cast<float>(full_resolution) * coverage * scale;

	uint32_t resolution = k_min_punctual_resolution;
	while ((resolution * 2) <= full_resolution && static_cast<float>(resolution * 2) <= target) {
		resolution *= 2;
	}
	return resolution;
}

inline constexpr uint32_t k_spot_layer_base = 0;

[[nodiscard]]
inline auto pointLayerBase() -> uint32_t {
	return spotShadowSlots();
}

[[nodiscard]]
inline auto punctualLayerCount() -> uint32_t {
	return std::max(spotShadowSlots() + (pointShadowSlots() * k_cube_faces), 1u);
}

inline constexpr uint32_t k_max_shadow_views = k_cascade_count + k_max_spot_shadows + (k_max_point_shadows * k_cube_faces);

inline constexpr float k_caster_tolerance = 0.01f;
inline constexpr float k_punctual_near = 0.05f;

inline constexpr float k_cube_face_guard_texels = 4.0f;

}
