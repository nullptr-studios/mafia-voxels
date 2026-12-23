/**
 * @file selection_outline.hpp
 * @author dario
 * @date 16/10/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/gpu_sync.hpp"
#include "renderer/core/vulkan_common.hpp"
#include "renderer/fwd.hpp"
#include "renderer/resources/post_process_target.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/voxel/voxel_gpu_storage.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <vector>

namespace renderer {
class VulkanCore;
class VoxelGpuStorage;

class SelectionOutline {
public:
	SelectionOutline(const VulkanCore& core, vk::Format output_format, vk::Format depth_format, vk::Extent2D extent);

	void onResize(vk::Extent2D extent);

	void recordMask(vk::CommandBuffer cmd, uint32_t frame_index, vk::ImageView scene_depth);

	void recordOutline(vk::CommandBuffer cmd, uint32_t frame_index);

private:
	struct MaskPush {
		uint32_t instance = 0;
		uint32_t test_occlusion = 0;
		std::array<uint32_t, 2> pad {};
		glm::vec4 color {0.0f};
	};

	struct OutlinePush {
		glm::vec4 solid_color {0.0f};
		glm::vec4 hidden_color {0.0f};
		glm::ivec4 rect {0};
		float blend = 1.0f;
		std::array<float, 3> pad {};
	};

	static constexpr uint32_t k_max_volumes = 64;

	void createTargets(vk::Extent2D extent);
	void createMaskPipelines(vk::Format output_format, vk::Format depth_format, vk::Extent2D extent);
	void createOutlinePipelines(vk::Format output_format, vk::Format depth_format, vk::Extent2D extent);

	auto prepareVolumes(uint32_t frame_index) -> uint32_t;

	void recordHighlights(vk::CommandBuffer cmd, uint32_t frame_index);

	void recordResolve(vk::CommandBuffer cmd, uint32_t frame_index, bool reset);

	const VulkanCore* m_core = nullptr;

	vk::Format m_mask_format = vk::Format::eUndefined;
	vk::Extent2D m_extent {};
	std::optional<vma::raii::Image> m_mask;
	std::optional<vk::raii::ImageView> m_mask_attachment;
	std::optional<vk::raii::ImageView> m_mask_sampled;
	sync::ImageState m_mask_state;
	std::optional<vk::raii::Sampler> m_sampler;

	ShaderLayout m_mask_layout;
	VulkanPipeline m_mesh_pipeline;
	VulkanPipeline m_voxel_pipeline;
	VulkanPipeline m_highlight_pipeline;
	uint32_t m_highlight_first = 0;
	std::vector<glm::vec4> m_highlight_colors;
	std::vector<vk::raii::DescriptorSet> m_mask_sets;
	std::vector<vk::raii::DescriptorSet> m_voxel_sets;
	std::vector<vma::raii::Buffer> m_volume_buffers;
	VoxelBufferTable m_voxel_buffers;
	DescriptorCache<vk::ImageView> m_bound_depth;
	DescriptorCache<std::shared_ptr<const VoxelGpuStorage>> m_bound_storage;

	ShaderLayout m_outline_layout;
	VulkanPipeline m_resolve_pipeline;
	VulkanPipeline m_composite_pipeline;
	std::vector<vk::raii::DescriptorSet> m_outline_sets;
	DescriptorCache<std::array<vk::ImageView, 3>> m_bound_outline;

	std::array<PostProcessTarget, 2> m_coverage;
	uint32_t m_write = 0;
	bool m_history_valid = false;
	glm::mat4 m_history_view_projection {1.0f};
	std::vector<glm::mat4> m_history_models;

	bool m_drawn = false;
	vk::Rect2D m_outline_rect {};
};

}
