/**
 * @file renderer_settings.hpp
 * @author dario
 * @date 16/08/2026
 */

#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <toast/settings/value.hpp>

namespace renderer {

class VulkanRenderer;

inline constexpr std::string_view k_hdr_output = "renderer.display.hdr";

inline constexpr std::string_view k_debug_overlay_in_game = "renderer.display.debug_overlay";

void registerRendererStartupSettings();

void registerRendererSettings(VulkanRenderer& renderer);

[[nodiscard]]
auto presetDrivenValue(std::string_view path) -> std::optional<toast::params::Value>;

void testSetPreset(uint32_t preset);

}
