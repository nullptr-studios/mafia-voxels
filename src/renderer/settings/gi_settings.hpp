/**
 * @file gi_settings.hpp
 * @author Xein
 * @date 08 Dec 2026
 */

#pragma once

#include <atomic>
#include <cstdint>

namespace renderer {

struct GiSettings {
	static constexpr uint32_t k_quality_custom = 4;

	std::atomic_bool enabled {true};
	std::atomic<uint32_t> quality {2};
	std::atomic<float> intensity {2.0f};
	std::atomic<float> clip_cell {0.2f};
	std::atomic<uint32_t> clip_resolution {128};
	std::atomic<uint32_t> clip_levels {4};
	std::atomic<uint32_t> clip_debug_view {0};
	std::atomic<uint32_t> clip_debug_mode {0};
};

}
