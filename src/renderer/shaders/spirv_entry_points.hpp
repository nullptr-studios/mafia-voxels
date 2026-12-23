/**
 * @file spirv_entry_points.hpp
 * @author dario
 * @date 14/08/2026
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <toast/export.hpp>
#include <utility>
#include <vector>

namespace renderer::spirv {

enum class ExecutionModel : uint16_t {
	vertex = 0,
	fragment = 4,
	compute = 5,
	task = 5364,
	mesh = 5365,
};

[[nodiscard]]
auto entryPointNames(std::span<const std::byte> spirv, ExecutionModel model) -> std::vector<std::string>;

[[nodiscard]]
auto resolveEntryPoint(
    std::span<const std::byte> spirv, ExecutionModel model, const std::string& requested, std::string_view debug_name
) -> std::string;

[[nodiscard]]
auto VOXEL_API isBundle(std::span<const std::byte> bytes) -> bool;

[[nodiscard]]
auto VOXEL_API makeBundle(const std::vector<std::pair<std::string, std::vector<std::byte>>>& entries) -> std::vector<std::byte>;

[[nodiscard]]
auto VOXEL_API bundleEntry(std::span<const std::byte> bytes, std::string_view entry) -> std::span<const std::byte>;

}
