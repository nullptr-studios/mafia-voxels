/**
 * @file vulkan_sampler.hpp
 * @author dario
 * @date 16 Jul 2026
 */

#pragma once

#include "renderer/core/vulkan_common.hpp"

#include <string_view>

namespace renderer {
class VulkanCore;

class VulkanSampler {
public:
	VulkanSampler() = default;
	VulkanSampler(const VulkanCore& core, const vk::SamplerCreateInfo& info, std::string_view debug_name = {});

	[[nodiscard]]
	auto handle() const -> VkSampler {
		return *m_sampler;
	}

private:
	vk::raii::Sampler m_sampler = nullptr;
};

}
