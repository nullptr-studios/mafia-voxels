/**
 * @file hardness.hpp
 * @author Xein
 * @date 12 Oct 2026
 * @api VOXEL_API
 */

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <toast/types.hpp>

namespace voxel {

enum class Hardness : u8 {
	soft,
	medium,
	hard,
};

inline constexpr std::array<std::string_view, 3> k_hardness_names {"soft", "medium", "hard"};

inline constexpr Hardness k_hardest = Hardness::hard;

[[nodiscard]]
constexpr auto hardnessName(Hardness hardness) -> std::string_view {
	const auto index = static_cast<usize>(hardness);
	return index < k_hardness_names.size() ? k_hardness_names[index] : std::string_view {};
}

[[nodiscard]]
constexpr auto hardnessFromName(std::string_view name) -> std::optional<Hardness> {
	for (usize i = 0; i < k_hardness_names.size(); ++i) {
		if (k_hardness_names[i] == name) {
			return static_cast<Hardness>(i);
		}
	}
	return std::nullopt;
}

[[nodiscard]]
constexpr auto canBreak(Hardness max_hardness, Hardness material) -> bool {
	return static_cast<u8>(material) <= static_cast<u8>(max_hardness);
}

}
