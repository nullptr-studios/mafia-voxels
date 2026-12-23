/**
 * @file blue_noise.hpp
 * @author dario
 * @date 18/10/2026
 */

#pragma once

#include <cstdint>
#include <vector>

namespace renderer::blue_noise {

inline constexpr uint32_t k_size = 64;

[[nodiscard]]
auto generate(uint32_t seed) -> std::vector<uint8_t>;

[[nodiscard]]
auto generatePacked() -> std::vector<uint32_t>;

}
