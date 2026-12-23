#include "renderer/pipelines.hpp"

#include "renderer/depth.hpp"
#include "renderer/resources/scene_descriptor_set.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/shader_reflection.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <cstring>
#include <nlohmann/json.hpp>
#include <toast/log.hpp>

namespace renderer {

struct Pipeline::Impl {
	ShaderReflection reflection;
	ShaderLayout layout;
	VulkanPipeline pipeline;
};

struct SceneSet::Impl {
	SceneDescriptorSets sets;
};

namespace {

auto reflectionOf(const ShaderBlob& blob) -> std::optional<ShaderReflection> {
	const nlohmann::json json = nlohmann::json::parse(blob.reflection_json, nullptr, false);
	if (json.is_discarded()) {
		return std::nullopt;
	}
	return ShaderReflection::fromJson(json);
}

auto toPreset(Blend blend) -> VulkanPipeline::BlendPreset {
	switch (blend) {
		case Blend::none: return VulkanPipeline::BlendPreset::none;
		case Blend::alpha: return VulkanPipeline::BlendPreset::alpha;
		case Blend::premultiplied: return VulkanPipeline::BlendPreset::premultiplied;
		case Blend::additive: return VulkanPipeline::BlendPreset::additive;
		case Blend::dual_source: return VulkanPipeline::BlendPreset::dual_source;
	}
	return VulkanPipeline::BlendPreset::none;
}

}

Pipeline::Pipeline() = default;
Pipeline::~Pipeline() = default;

auto Pipeline::isReady() const noexcept -> bool {
	return m_impl != nullptr && m_impl->pipeline.isReady();
}

auto Pipeline::pipeline() const noexcept -> vk::Pipeline {
	return m_impl != nullptr ? *m_impl->pipeline.getPipeline() : vk::Pipeline {};
}

auto Pipeline::layout() const noexcept -> vk::PipelineLayout {
	return m_impl != nullptr ? *m_impl->layout.getPipelineLayout() : vk::PipelineLayout {};
}

auto Pipeline::setLayout(u32 set) const noexcept -> vk::DescriptorSetLayout {
	if (m_impl == nullptr || set >= m_impl->layout.getDescriptorSetLayouts().size()) {
		return {};
	}
	return *m_impl->layout.getDescriptorSetLayouts()[set];
}

auto Pipeline::setCount() const noexcept -> u32 {
	return m_impl != nullptr ? static_cast<u32>(m_impl->layout.getDescriptorSetLayouts().size()) : 0u;
}

auto Pipeline::bindings(u32 set) const -> std::vector<PipelineBinding> {
	std::vector<PipelineBinding> out;
	if (m_impl == nullptr) {
		return out;
	}
	for (const ShaderBinding& binding : m_impl->reflection.bindings) {
		if (binding.set != set) {
			continue;
		}
		vk::DescriptorType type = vk::DescriptorType::eUniformBuffer;
		switch (binding.kind) {
			case ShaderBindingKind::uniform_buffer: type = vk::DescriptorType::eUniformBuffer; break;
			case ShaderBindingKind::storage_buffer: type = vk::DescriptorType::eStorageBuffer; break;
			case ShaderBindingKind::combined_image_sampler: type = vk::DescriptorType::eCombinedImageSampler; break;
			case ShaderBindingKind::sampled_image: type = vk::DescriptorType::eSampledImage; break;
			case ShaderBindingKind::sampler: type = vk::DescriptorType::eSampler; break;
			case ShaderBindingKind::storage_image: type = vk::DescriptorType::eStorageImage; break;
			case ShaderBindingKind::acceleration_structure: type = vk::DescriptorType::eAccelerationStructureKHR; break;
		}
		out.push_back({.binding = binding.binding, .type = type, .count = binding.count, .name = binding.name});
	}
	return out;
}

auto createPipeline(const PipelineDesc& desc, std::string_view name) -> std::unique_ptr<Pipeline> {
	if (VulkanRenderer::instance == nullptr || desc.shader == nullptr) {
		return nullptr;
	}
	const auto reflection = reflectionOf(*desc.shader);
	if (!reflection.has_value()) {
		TOAST_ERROR("Render", "Pipeline '{}': the reflection of the shader does not parse", name);
		return nullptr;
	}

	const VulkanCore& core = VulkanRenderer::instance->getCore();
	auto pipeline = std::make_unique<Pipeline>();
	pipeline->m_impl = std::make_unique<Pipeline::Impl>();
	pipeline->m_impl->reflection = *reflection;
	pipeline->m_impl->layout.rebuild(core, *reflection, name);

	VulkanPipeline::Config config;
	config.pipeline_type = desc.compute ? VulkanPipeline::PipelineType::compute : VulkanPipeline::PipelineType::graphics;
	config.debug_name = std::string(name);
	if (!desc.color_formats.empty()) {
		config.color_format = desc.color_formats.front();
		config.extra_color_formats.assign(desc.color_formats.begin() + 1, desc.color_formats.end());
	}
	config.depth_format = desc.depth_format;
	config.depth_only = desc.depth_only;
	config.depth_fragment = desc.depth_fragment;
	config.extent = VulkanRenderer::instance->renderExtent();
	if (config.extent.width == 0 || config.extent.height == 0) {
		config.extent = vk::Extent2D {1, 1};
	}
	config.write_extra_color = desc.write_extra_color;
	config.write_color = desc.write_color;
	config.write_color_alpha = desc.write_color_alpha;
	config.extra_blend_mask = desc.extra_blend_mask;
	config.topology = desc.topology;
	config.cull_mode = desc.cull_mode;
	config.front_face = desc.front_face;
	config.depth_test = desc.depth_test;
	config.depth_write = desc.depth_write;
	config.depth_compare = desc.depth_compare.value_or(depth::k_closer);
	config.blend_enable = desc.blend != Blend::none;
	config.blend_preset = toPreset(desc.blend);
	config.specialization_constants = desc.specialization_constants;
	config.vertex_entry = desc.vertex_entry;
	config.fragment_entry = desc.fragment_entry;
	config.compute_entry = desc.compute_entry;
	config.pipeline_layout = *pipeline->m_impl->layout.getPipelineLayout();

	const auto copy_spirv = [](const ShaderBlob& blob, std::vector<std::byte>& out) {
		out.resize(blob.spirv.size() * sizeof(u32));
		std::memcpy(out.data(), blob.spirv.data(), out.size());
	};
	copy_spirv(*desc.shader, config.shader_spirv);
	config.mesh_entry = desc.mesh_entry;
	config.task_entry = desc.task_entry;
	if (desc.task_shader != nullptr) {
		copy_spirv(*desc.task_shader, config.task_spirv);
	}
	if (desc.fragment_shader != nullptr) {
		copy_spirv(*desc.fragment_shader, config.fragment_spirv);
	}
	if (desc.fragment_shading_rate.has_value()) {
		config.fragment_shading_rate = *desc.fragment_shading_rate;
	}

	pipeline->m_impl->pipeline.rebuild(core, config);
	if (!pipeline->m_impl->pipeline.isReady()) {
		return nullptr;
	}
	return pipeline;
}

SceneSet::SceneSet() = default;
SceneSet::~SceneSet() = default;

void SceneSet::refresh(u32 frame_index) {
	if (m_impl != nullptr) {
		m_impl->sets.updateTlas(frame_index);
	}
}

auto SceneSet::set(u32 frame_index) const noexcept -> vk::DescriptorSet {
	return m_impl != nullptr ? m_impl->sets.get(frame_index) : vk::DescriptorSet {};
}

auto createSceneSet(const ShaderBlob& shader, vk::DescriptorSetLayout set0_layout, std::string_view owner)
    -> std::unique_ptr<SceneSet> {
	if (VulkanRenderer::instance == nullptr || !set0_layout) {
		return nullptr;
	}
	const auto reflection = reflectionOf(shader);
	if (!reflection.has_value()) {
		return nullptr;
	}
	auto scene = std::make_unique<SceneSet>();
	scene->m_impl = std::make_unique<SceneSet::Impl>();
	scene->m_impl->sets.create(VulkanRenderer::instance->getCore(), *reflection, set0_layout, owner);
	return scene;
}

}
