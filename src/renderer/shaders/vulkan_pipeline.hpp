/**
 * @file vulkan_pipeline.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include "renderer/core/vulkan_common.hpp"
#include "renderer/depth.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace renderer {

struct PipelineBuildActivity {
	uint64_t built = 0;
	std::vector<std::string> building;
};

[[nodiscard]]
auto pipelineBuildActivity() -> PipelineBuildActivity;

[[nodiscard]]
auto pipelinesBuilt() noexcept -> uint64_t;

class VulkanCore;

class VulkanPipeline {
public:
	enum class PipelineType : uint8_t {
		graphics,
		compute
	};

	enum class BlendPreset : uint8_t {
		none,
		alpha,            // srcAlpha 1-srcAlpha
		premultiplied,    // one 1-srcAlpha
		additive,         // one one
		multiply,         // dstColor zero
		dual_source,      // one src1Color and needs dualSrcBlend
	};

	struct Config {
		PipelineType pipeline_type = PipelineType::graphics;
		std::string debug_name;

		vk::Format color_format = vk::Format::eUndefined;
		std::optional<vk::Format> depth_format;
		std::optional<vk::Format> stencil_format;
		vk::Extent2D extent;

		std::vector<vk::Format> extra_color_formats;

		bool write_extra_color = false;

		uint32_t extra_blend_mask = 0;

		bool write_color_alpha = false;

		bool write_color = true;

		bool depth_only = false;

		bool depth_fragment = false;

		uint32_t view_mask = 0;

		// TODO move into its own shader class
		std::vector<std::byte> shader_spirv;
		std::string vertex_entry = "vertexMain";
		std::string mesh_entry;
		std::string task_entry;
		std::vector<std::byte> task_spirv;
		std::vector<std::byte> fragment_spirv;
		std::string fragment_entry = "fragmentMain";
		std::string compute_entry = "computeMain";

		vk::PipelineLayout pipeline_layout = nullptr;

		std::vector<vk::VertexInputBindingDescription> vertex_bindings;
		std::vector<vk::VertexInputAttributeDescription> vertex_attributes;

		vk::PrimitiveTopology topology = vk::PrimitiveTopology::eTriangleList;

		vk::CullModeFlags cull_mode = vk::CullModeFlagBits::eBack;
		vk::FrontFace front_face = vk::FrontFace::eCounterClockwise;    // counter clockwise due to the inverted projection matrix

		bool depth_test = true;
		bool depth_write = true;
		vk::CompareOp depth_compare = depth::k_closer;

		bool stencil_replace = false;

		bool depth_clamp = false;

		float depth_bias_constant = 0.0f;
		float depth_bias_slope = 0.0f;
		bool blend_enable = false;
		BlendPreset blend_preset = BlendPreset::none;

		vk::Extent2D fragment_shading_rate {1, 1};

		std::vector<uint32_t> specialization_constants;
	};

	VulkanPipeline() = default;
	explicit VulkanPipeline(const VulkanCore& core, const Config& config);
	~VulkanPipeline() = default;

	VulkanPipeline(const VulkanPipeline&) = delete;
	auto operator=(const VulkanPipeline&) -> VulkanPipeline& = delete;
	VulkanPipeline(VulkanPipeline&&) = delete;
	auto operator=(VulkanPipeline&&) -> VulkanPipeline& = delete;

	auto rebuild(const VulkanCore& core, const Config& config) -> void;
	auto reset() -> void;

	[[nodiscard]]
	auto isReady() const -> bool {
		return m_pipeline != nullptr;
	}

	[[nodiscard]]
	auto getPipeline() const -> const vk::raii::Pipeline& {
		return m_pipeline;
	}

private:
	std::optional<vk::raii::ShaderModule> m_shader_module;
	std::optional<vk::raii::ShaderModule> m_task_module;
	std::optional<vk::raii::ShaderModule> m_fragment_module;
	vk::raii::Pipeline m_pipeline = nullptr;
};

}    // namespace renderer
