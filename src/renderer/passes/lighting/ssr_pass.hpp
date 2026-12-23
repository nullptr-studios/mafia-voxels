/**
 * @file ssr_pass.hpp
 * @author dario
 * @date 07/08/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/vulkan_common.hpp"
#include "renderer/fwd.hpp"
#include "renderer/pass_names.hpp"
#include "renderer/passes.hpp"
#include "renderer/resources/hiz_pyramid.hpp"
#include "renderer/resources/post_process_target.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"

#include <array>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

namespace renderer {
class VulkanCore;

class SsrPass : public IPostProcessPass {
public:
	SsrPass(const VulkanCore& core, vk::Format scene_format, vk::Extent2D extent);

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return pass_names::k_ssr;
	}

	auto record(vk::CommandBuffer cmd, uint32_t frame_index, vk::ImageView source_view) -> vk::ImageView override;

	void onResize(vk::Extent2D extent) override;

private:
	struct Params {
		glm::mat4 view_projection {1.0f};
		glm::mat4 inverse_view_projection {1.0f};
		glm::vec4 camera_position {0.0f};
		glm::vec4 tuning {0.0f};
		glm::vec4 marching {0.0f};
		glm::vec4 pyramid {0.0f};
	};

	static constexpr vk::Format k_hit_format = vk::Format::eR32G32B32A32Sfloat;
	static constexpr vk::Format k_reflection_format = vk::Format::eR16G16B16A16Sfloat;

	static constexpr uint32_t k_binding_count = 11;

	void createResources(const VulkanCore& core);
	void createTargets(const VulkanCore& core, vk::Extent2D extent);

	const VulkanCore* m_core = nullptr;
	vk::Format m_scene_format = vk::Format::eUndefined;

	ShaderLayout m_shader_layout;
	VulkanPipeline m_trace_pipeline;
	VulkanPipeline m_resolve_pipeline;
	VulkanPipeline m_temporal_pipeline;
	VulkanPipeline m_composite_pipeline;

	vk::raii::Sampler m_sampler = nullptr;
	vk::raii::Sampler m_point_sampler = nullptr;

	std::vector<vk::raii::DescriptorSet> m_descriptor_sets;
	DescriptorCache<std::array<vk::ImageView, 6>> m_bound_views;

	std::array<HiZPyramid, 2> m_hiz;

	PostProcessTarget m_hit_target;
	PostProcessTarget m_resolve_target;
	std::array<PostProcessTarget, 2> m_history;
	PostProcessTarget m_target;

	uint32_t m_parity = 0;
	bool m_history_valid = false;
	uint64_t m_last_sequence = 0;
};

}
