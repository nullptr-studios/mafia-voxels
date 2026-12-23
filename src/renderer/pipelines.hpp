/**
 * @file pipelines.hpp
 * @author Xein
 * @date 7 Dec 2026
 */

#pragma once

#include "renderer/gpu.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <toast/types.hpp>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace renderer {

enum class Blend : u8 {
	none,
	alpha,
	premultiplied,
	additive,
	dual_source,
};

struct PipelineDesc {
	std::shared_ptr<const ShaderBlob> shader;

	bool compute = false;
	std::string vertex_entry = "vertexMain";
	std::string fragment_entry = "fragmentMain";
	std::string compute_entry = "computeMain";

	std::string mesh_entry;
	std::string task_entry;
	std::shared_ptr<const ShaderBlob> task_shader;
	std::shared_ptr<const ShaderBlob> fragment_shader;
	std::optional<vk::Extent2D> fragment_shading_rate;

	std::vector<vk::Format> color_formats;
	std::optional<vk::Format> depth_format;
	bool depth_only = false;
	bool depth_fragment = false;

	vk::PrimitiveTopology topology = vk::PrimitiveTopology::eTriangleList;
	vk::CullModeFlags cull_mode = vk::CullModeFlagBits::eBack;
	vk::FrontFace front_face = vk::FrontFace::eCounterClockwise;

	bool depth_test = true;
	bool depth_write = true;
	std::optional<vk::CompareOp> depth_compare;

	Blend blend = Blend::none;
	u32 extra_blend_mask = 0;
	bool write_extra_color = true;
	bool write_color = true;
	bool write_color_alpha = false;

	std::vector<u32> specialization_constants;
};

struct PipelineBinding {
	u32 binding = 0;
	vk::DescriptorType type = vk::DescriptorType::eUniformBuffer;
	u32 count = 1;
	std::string name;
};

class VOXEL_API Pipeline {
public:
	Pipeline();
	~Pipeline();

	Pipeline(const Pipeline&) = delete;
	auto operator=(const Pipeline&) -> Pipeline& = delete;

	[[nodiscard]]
	auto isReady() const noexcept -> bool;
	[[nodiscard]]
	auto pipeline() const noexcept -> vk::Pipeline;
	[[nodiscard]]
	auto layout() const noexcept -> vk::PipelineLayout;
	[[nodiscard]]
	auto setLayout(u32 set) const noexcept -> vk::DescriptorSetLayout;
	[[nodiscard]]
	auto setCount() const noexcept -> u32;
	[[nodiscard]]
	auto bindings(u32 set) const -> std::vector<PipelineBinding>;

	struct Impl;

private:
	friend VOXEL_API auto createPipeline(const PipelineDesc& desc, std::string_view name) -> std::unique_ptr<Pipeline>;

	std::unique_ptr<Impl> m_impl;
};

[[nodiscard]]
VOXEL_API auto createPipeline(const PipelineDesc& desc, std::string_view name) -> std::unique_ptr<Pipeline>;

class VOXEL_API SceneSet {
public:
	SceneSet();
	~SceneSet();

	SceneSet(const SceneSet&) = delete;
	auto operator=(const SceneSet&) -> SceneSet& = delete;

	void refresh(u32 frame_index);

	[[nodiscard]]
	auto set(u32 frame_index) const noexcept -> vk::DescriptorSet;

	struct Impl;

private:
	friend VOXEL_API auto createSceneSet(const ShaderBlob& shader, vk::DescriptorSetLayout set0_layout, std::string_view owner)
	    -> std::unique_ptr<SceneSet>;

	std::unique_ptr<Impl> m_impl;
};

[[nodiscard]]
VOXEL_API auto createSceneSet(const ShaderBlob& shader, vk::DescriptorSetLayout set0_layout, std::string_view owner)
    -> std::unique_ptr<SceneSet>;

}
