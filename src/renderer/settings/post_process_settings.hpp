/**
 * @file post_process_settings.hpp
 * @author dario
 * @date 19/08/2026
 * @api VOXEL_API
 */

#pragma once
#include "renderer/assets/texture.hpp"

#include <cstdint>

namespace renderer {

struct PostProcessSettings {
	struct Bloom {
		float threshold = 1.0f;
		float knee = 0.5f;
		float filter_radius = 1.0f;
		float strength = 0.05f;
	} bloom;

	struct LensFlare {
		float intensity = 0.009f;
		float threshold = 1.0f;
		float threshold_range = 1.0f;
		float ghost_intensity = 2.0f;
		float chroma_shift = 0.015f;
		float halo_intensity = 1.0f;
		float halo_width = 0.41f;
		float halo_mask = 0.124f;
		float halo_compression = 1.0f;
		float glare_intensity = 0.2f;
		float glare_divider = 162.0f;
		float anamorphic_intensity = 1.0f;
		float anamorphic_tint = 0.6f;
		float dirt_intensity = 0.0f;
		float halo_thickness = 0.09f;
		float halo_dispersion = 0.056f;
		float halo_tint_r = 1.0f;
		float halo_tint_g = 1.0f;
		float halo_tint_b = 1.0f;
		assets::Handle<Texture> dirt_texture;
	} lens_flare;

	struct Tonemap {
		float exposure = 1.0f;
		uint32_t mode = 2;
		float gt_contrast_dip = 1.28f;
		float chromatic_aberration = 0.0f;
		float gamma = 2.2f;
		float contrast = 1.0f;
		float saturation = 1.0f;
		float vignette = 0.0f;
		float grain = 0.0f;

		bool auto_exposure = true;
		float auto_exposure_min = -5.0f;
		float auto_exposure_max = 8.0f;
		float adapt_speed_up = 3.0f;
		float adapt_speed_down = 1.0f;
	} tonemap;

	struct ColorGrading {
		float temperature = 0.0f;
		float tint = 0.0f;
		float color_filter_r = 1.0f;
		float color_filter_g = 1.0f;
		float color_filter_b = 1.0f;
		float hue_shift = 0.0f;
		float lift_r = 1.0f;
		float lift_g = 1.0f;
		float lift_b = 1.0f;
		float lift_offset = 0.0f;
		float gamma_r = 1.0f;
		float gamma_g = 1.0f;
		float gamma_b = 1.0f;
		float gamma_offset = 0.0f;
		float gain_r = 1.0f;
		float gain_g = 1.0f;
		float gain_b = 1.0f;
		float gain_offset = 0.0f;
		assets::Handle<Texture> lut;
		float lut_intensity = 1.0f;
	} color_grading;

	struct Fxaa {
		float contrast_threshold = 0.0312f;
		float relative_threshold = 0.125f;
		float subpixel_blending = 0.75f;
	} fxaa;

	struct Ssr {
		float intensity = 1.0f;

		float max_roughness = 0.6f;

		float thickness = 0.5f;

		float stride = 0.15f;

		uint32_t max_steps = 48;
	} ssr;

	struct Ssao {
		float radius = 0.5f;

		float strength = 1.0f;

		float range_cutoff = 1.0f;

		uint32_t sample_count = 16;
	} ssao;

	struct Fog {
		float density = 0.005f;
		float height = 0.0f;
		float height_falloff = 0.0f;
		float albedo_r = 1.0f;
		float albedo_g = 1.0f;
		float albedo_b = 1.0f;
		float anisotropy = 0.3f;
		float ambient = 1.0f;
		float distance = 64.0f;
	} fog;
};

}
