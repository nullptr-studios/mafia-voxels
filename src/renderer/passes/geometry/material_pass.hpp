/**
 * @file material_pass.hpp
 * @author Xein
 * @date 17 Jul 2026
 */

#pragma once

#include "renderer/assets/material.hpp"
#include "renderer/fwd.hpp"
#include "renderer/passes.hpp"
#include "renderer/resources/material_runtime.hpp"
#include "renderer/resources/scene_descriptor_set.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <atomic>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace renderer {
class VulkanCore;

class MaterialPass : public IRenderPass {
public:
	MaterialPass(
	    const VulkanCore& core, Material* root_material, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent
	);

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return m_name;
	}

	~MaterialPass() override;

	MaterialPass(const MaterialPass&) = delete;
	auto operator=(const MaterialPass&) -> MaterialPass& = delete;
	MaterialPass(MaterialPass&&) = delete;
	auto operator=(MaterialPass&&) -> MaterialPass& = delete;

	void update(uint32_t frame_index, float dt) override;

	void record(vk::CommandBuffer cmd, uint32_t frame_index, uint32_t image_index) override;

	void recordInstance(vk::CommandBuffer cmd, uint32_t frame_index, const MeshInstanceProxy& proxy);

	void finishPendingBuild();

	[[nodiscard]]
	auto rootMaterial() const -> Material* {
		return m_root_material;
	}

	void markShadersDirty() { m_rebuild_pending.store(true, std::memory_order_release); }

	void markValuesDirty() { m_values_dirty.store(true, std::memory_order_release); }

	[[nodiscard]]
	auto isValid() const -> bool {
		return m_built != nullptr;
	}

	[[nodiscard]]
	auto usesCutout() const noexcept -> bool {
		return m_built != nullptr && m_built->uses_cutout;
	}

	[[nodiscard]]
	auto isBlended() const -> bool {
		return m_root_material != nullptr && m_root_material->settings().blend_mode != BlendMode::opaque;
	}

private:
	[[nodiscard]]
	static auto resolvedAlphaCutoffOf(MaterialRuntime& runtime) -> float;

	struct InstanceResources {
		std::unique_ptr<MaterialRuntime> runtime;

		struct UboBuffer {
			uint32_t set = 0;
			uint32_t binding = 0;
			std::vector<std::optional<vma::raii::Buffer>> buffers;
		};

		std::vector<UboBuffer> ubo_buffers;
		std::vector<std::vector<vk::raii::DescriptorSet>> sets;

		struct BoundView {
			vk::ImageView view;
			uint64_t generation = 0;

			auto operator==(const BoundView&) const -> bool = default;
		};

		std::vector<std::vector<BoundView>> bound_views;
	};

	struct Built {
		Built(const VulkanCore& core, Material* material) : runtime(core, material) { }

		MaterialRuntime runtime;
		ShaderLayout layout;
		VulkanPipeline pipeline;
		bool uses_cutout = false;

		SceneDescriptorSets scene_sets;
		std::unordered_map<Material*, InstanceResources> instances;
	};

	struct BuildInputs {
		const VulkanCore* core = nullptr;
		Material* root_material = nullptr;
		std::string name;
		vk::Format color_format = vk::Format::eUndefined;
		vk::Format depth_format = vk::Format::eUndefined;
		vk::Extent2D extent;
	};

	static auto build(const BuildInputs& inputs) -> std::shared_ptr<Built>;
	void startBuild();
	void adopt(std::shared_ptr<Built> built);

	void drawInstance(
	    Built& built, vk::CommandBuffer cmd, uint32_t frame_index, const MeshInstanceProxy& proxy, vk::Buffer posed_vertices,
	    uint32_t posed_vertex_offset, Material** bound_material, uint32_t instance_count = 1
	);

	auto ensureInstanceResources(Built& built, Material* material) -> InstanceResources*;
	void updateInstanceDescriptors(InstanceResources& res, uint32_t frame_index);

	const VulkanCore* m_core = nullptr;
	Material* m_root_material = nullptr;

	assets::Handle<Material> m_root_material_ref;
	std::string m_name;

	vk::Format m_color_format = vk::Format::eUndefined;
	vk::Format m_depth_format = vk::Format::eUndefined;
	vk::Extent2D m_extent;

	std::shared_ptr<Built> m_built;
	std::future<std::shared_ptr<Built>> m_pending_build;

	std::vector<std::byte> m_push_scratch;
	std::vector<uint32_t> m_draw_order;

	std::atomic_bool m_rebuild_pending {false};
	std::atomic_bool m_values_dirty {false};
	float m_last_mip_bias = 0.0f;
};

}
