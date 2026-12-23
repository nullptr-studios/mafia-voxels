/**
 * @file taa_pass.hpp
 * @author dario
 * @date 25/09/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/vulkan_common.hpp"
#include "renderer/fwd.hpp"
#include "renderer/passes.hpp"
#include "renderer/passes/post/motion_fill.hpp"
#include "renderer/resources/post_process_target.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/upscale/dlss_upscaler.hpp"

#include <array>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace renderer {
class VulkanCore;

class TaaPass : public IPostProcessPass {
public:
	static constexpr uint32_t k_render_mode_motion = 26;

	TaaPass(const VulkanCore& core, vk::Format scene_format, vk::Extent2D extent);

	[[nodiscard]]
	auto atOutputResolution() const -> bool override {
		return true;
	}

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return "TAA";
	}

	auto record(vk::CommandBuffer cmd, uint32_t frame_index, vk::ImageView source_view) -> vk::ImageView override;

	void onResize(vk::Extent2D extent) override;

	[[nodiscard]]
	auto resolvedHistory() const noexcept -> vk::ImageView {
		return m_history_valid ? m_targets[m_write ^ 1u].view() : vk::ImageView {};
	}

	[[nodiscard]]
	auto dlssFailureReason() const -> std::string {
		return m_dlss.failureReason();
	}

private:
	struct Params {
		glm::vec4 texel {0.0f};
		glm::vec4 tuning {0.0f};
		glm::vec4 source {0.0f};
		glm::vec4 adapt {0.0f};
	};

	void createResources(const VulkanCore& core);
	void createTargets(const VulkanCore& core, vk::Extent2D extent);
	auto recordDlss(
	    vk::CommandBuffer cmd, vk::ImageView source_view, const PostProcessTarget& target, glm::vec2 jitter_pixels, bool reset
	) -> bool;

	const VulkanCore* m_core = nullptr;
	vk::Format m_scene_format = vk::Format::eUndefined;

	DlssUpscaler m_dlss;
	MotionFill m_motion_fill;

	ShaderLayout m_shader_layout;
	VulkanPipeline m_pipeline;

	vk::raii::Sampler m_linear_sampler = nullptr;
	vk::raii::Sampler m_point_sampler = nullptr;

	std::vector<vk::raii::DescriptorSet> m_descriptor_sets;
	DescriptorCache<std::array<vk::ImageView, 3>> m_bound_views;

	std::array<PostProcessTarget, 2> m_targets;
	uint32_t m_write = 0;

	bool m_history_valid = false;
	bool m_dlss_source_logged = false;
	uint64_t m_last_sequence = 0;
	glm::mat4 m_last_view_projection {1.0f};
};

}
