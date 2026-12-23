/**
 * @file traced_specular_pass.hpp
 * @author dario
 * @date 25/10/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/vulkan_common.hpp"
#include "renderer/pass_names.hpp"
#include "renderer/passes.hpp"
#include "renderer/resources/hiz_pyramid.hpp"
#include "renderer/resources/post_process_target.hpp"
#include "renderer/resources/scene_descriptor_set.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/voxel/voxel_gpu_storage.hpp"

#include <array>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace renderer {
class VulkanCore;
class VoxelGpuStorage;

class TracedSpecularPass : public IPostProcessPass {
public:
	TracedSpecularPass(const VulkanCore& core, vk::Format scene_format, vk::Extent2D extent);

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return pass_names::k_traced_specular;
	}

	auto record(vk::CommandBuffer cmd, uint32_t frame_index, vk::ImageView source_view) -> vk::ImageView override;

	void onResize(vk::Extent2D extent) override;

	[[nodiscard]]
	auto isReady() const noexcept -> bool {
		return m_ready;
	}

private:
	struct Params {
		glm::mat4 inverse_view_projection {1.0f};
		glm::vec4 tracing {0.0f};
		glm::vec4 resolve {0.0f};
		glm::vec4 march {0.0f};
	};

	static constexpr vk::Format k_trace_format = vk::Format::eR16G16B16A16Sfloat;
	static constexpr vk::Format k_surface_format = vk::Format::eR32G32B32A32Uint;
	static constexpr vk::Format k_hit_format = vk::Format::eR32G32Uint;

	static constexpr vk::Format k_pyramid_format = vk::Format::eR16G16B16A16Sfloat;
	static constexpr uint32_t k_pyramid_levels = 6;

	static constexpr uint32_t k_image_bindings = 17;

	void createSets(const VulkanCore& core);
	void createTargets(const VulkanCore& core, vk::Extent2D extent);
	void createPyramid(const VulkanCore& core, vk::Extent2D extent);
	void recordPyramid(
	    vk::CommandBuffer cmd, vk::PipelineLayout layout, std::span<const vk::DescriptorSet> sets, const Params& params
	);

	const VulkanCore* m_core = nullptr;
	vk::Format m_scene_format = vk::Format::eUndefined;
	bool m_ready = false;

	ShaderLayout m_layout;
	VulkanPipeline m_surface_pipeline;
	VulkanPipeline m_trace_pipeline;
	VulkanPipeline m_shade_pipeline;
	VulkanPipeline m_resolve_pipeline;
	VulkanPipeline m_temporal_pipeline;
	VulkanPipeline m_composite_pipeline;
	VulkanPipeline m_pyramid_pipeline;
	VulkanPipeline m_filter_pipeline;
	SceneDescriptorSets m_scene_sets;

	vk::raii::Sampler m_point_sampler = nullptr;
	vk::raii::Sampler m_pyramid_sampler = nullptr;

	std::vector<vk::raii::DescriptorSet> m_storage_sets;
	VoxelBufferTable m_voxel_buffers;
	DescriptorCache<std::shared_ptr<const VoxelGpuStorage>> m_storage_bound;
	std::vector<vk::raii::DescriptorSet> m_image_sets;
	DescriptorCache<std::array<vk::ImageView, k_image_bindings>> m_image_bound;

	PostProcessTarget m_surface;
	PostProcessTarget m_trace;
	PostProcessTarget m_hit;
	PostProcessTarget m_resolved;
	std::array<PostProcessTarget, 2> m_history;
	PostProcessTarget m_filtered;
	PostProcessTarget m_target;
	std::array<HiZPyramid, 2> m_hiz;

	std::optional<vma::raii::Image> m_pyramid;
	std::optional<vk::raii::ImageView> m_pyramid_view;
	std::optional<vk::raii::ImageView> m_pyramid_top_view;
	vk::Extent2D m_pyramid_extent {};
	uint32_t m_pyramid_level_count = 0;
	sync::ImageState m_pyramid_state;

	uint32_t m_parity = 0;
	bool m_history_valid = false;
	uint64_t m_last_sequence = 0;
};

}
