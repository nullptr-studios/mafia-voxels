/**
 * @file volumetric_pass.hpp
 * @author dario
 * @date 26/10/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/vulkan_common.hpp"
#include "renderer/passes.hpp"
#include "renderer/resources/post_process_target.hpp"
#include "renderer/resources/scene_descriptor_set.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/voxel/voxel_gpu_storage.hpp"

#include <array>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace renderer {
class VulkanCore;
class VoxelGpuStorage;

class VolumetricPass : public IPostProcessPass {
public:
	struct Quality {
		uint32_t steps = 24;
		uint32_t lights = 8;
		bool light_shadows = true;
		uint32_t divisor = 2;
	};

	VolumetricPass(const VulkanCore& core, vk::Format scene_format, vk::Extent2D extent);

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return "Volumetrics";
	}

	auto record(vk::CommandBuffer cmd, uint32_t frame_index, vk::ImageView source_view) -> vk::ImageView override;

	void onResize(vk::Extent2D extent) override;

private:
	struct Params {
		glm::mat4 inverse_view_projection {1.0f};
		glm::vec4 medium {0.0f};
		glm::vec4 albedo {0.0f};
		glm::vec4 marching {0.0f};
		glm::vec4 quality {0.0f};
	};

	[[nodiscard]]
	static auto resolveQuality() -> Quality;

	static constexpr vk::Format k_scatter_format = vk::Format::eR16G16B16A16Sfloat;

	static constexpr uint32_t k_image_bindings = 6;

	void createTargets(const VulkanCore& core, vk::Extent2D extent, uint32_t divisor);

	const VulkanCore* m_core = nullptr;
	vk::Format m_scene_format = vk::Format::eUndefined;
	bool m_ready = false;

	ShaderLayout m_layout;
	VulkanPipeline m_ambient_pipeline;
	VulkanPipeline m_scatter_pipeline;
	VulkanPipeline m_temporal_pipeline;
	VulkanPipeline m_composite_pipeline;
	SceneDescriptorSets m_scene_sets;

	vk::raii::Sampler m_point_sampler = nullptr;
	vk::raii::Sampler m_linear_sampler = nullptr;

	std::vector<vk::raii::DescriptorSet> m_storage_sets;
	VoxelBufferTable m_voxel_buffers;
	std::vector<vma::raii::Buffer> m_ambient;
	DescriptorCache<std::shared_ptr<const VoxelGpuStorage>> m_storage_bound;

	std::vector<vk::raii::DescriptorSet> m_image_sets;
	DescriptorCache<std::array<vk::ImageView, k_image_bindings>> m_image_bound;

	PostProcessTarget m_scatter;
	std::array<PostProcessTarget, 2> m_history;
	PostProcessTarget m_target;

	vk::Extent2D m_extent {};
	uint32_t m_divisor = 2;
	uint32_t m_parity = 0;
	bool m_history_valid = false;
	uint64_t m_last_sequence = 0;
};

}
