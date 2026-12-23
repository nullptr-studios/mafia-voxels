/**
 * @file dlss_upscaler.hpp
 * @author dario
 * @date 22/11/2026
 */

#pragma once

#include "renderer/core/vulkan_common.hpp"

#include <glm/glm.hpp>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

struct NVSDK_NGX_Parameter;    // NOLINT
struct NVSDK_NGX_Handle;       // NOLINT

namespace renderer {
class VulkanCore;

struct DlssInputs {
	vk::ImageView color, depth, motion, reactive, output;
	vk::Image color_image, depth_image, motion_image, reactive_image, output_image;
	vk::Format color_format = vk::Format::eUndefined;
	vk::Format depth_format = vk::Format::eUndefined;
	vk::Extent2D render_extent, output_extent;
	glm::vec2 jitter_pixels {0.0f};
	bool reset = false;
};

class DlssUpscaler {
public:
	[[nodiscard]]
	static auto instanceExtensions() -> std::vector<const char*>;

	[[nodiscard]]
	static auto deviceExtensions(vk::Instance instance, vk::PhysicalDevice physical_device) -> std::vector<const char*>;

	explicit DlssUpscaler(const VulkanCore& core);
	~DlssUpscaler();

	DlssUpscaler(const DlssUpscaler&) = delete;
	auto operator=(const DlssUpscaler&) -> DlssUpscaler& = delete;

	[[nodiscard]]
	auto available() const noexcept -> bool {
		return m_available;
	}

	[[nodiscard]]
	auto failureReason() const -> std::string {
		const std::scoped_lock lock(m_runtime_mutex);
		return m_runtime_reason.empty() ? m_failure_reason : m_runtime_reason;
	}

	void setRuntimeReason(std::string reason) {
		const std::scoped_lock lock(m_runtime_mutex);
		m_runtime_reason = std::move(reason);
	}

	void ensureFeature(vk::CommandBuffer cmd, vk::Extent2D render_extent, vk::Extent2D output_extent);

	[[nodiscard]]
	auto evaluate(vk::CommandBuffer cmd, const DlssInputs& inputs) -> bool;

	void releaseFeature() noexcept;

private:
	[[nodiscard]]
	auto initialize() -> std::string;
	void release() noexcept;

	const VulkanCore* m_core = nullptr;
	NVSDK_NGX_Parameter* m_parameters = nullptr;
	NVSDK_NGX_Handle* m_feature = nullptr;
	vk::Extent2D m_feature_render {};
	vk::Extent2D m_feature_output {};
	bool m_create_failed = false;
	bool m_reset_pending = false;
	bool m_mismatch_logged = false;
	bool m_evaluate_failure_logged = false;
	bool m_ngx_initialized = false;

	bool m_available = false;
	std::string m_failure_reason;
	mutable std::mutex m_runtime_mutex;
	std::string m_runtime_reason;
};

}
