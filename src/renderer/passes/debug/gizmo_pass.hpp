/**
 * @file gizmo_pass.hpp
 * @author Xein
 * @date 21 Dec 2026
 *
 * @brief GizmoPass, which draws the editor's transform gizmo over the finished image.
 */

#pragma once

#ifndef VOXEL_NO_EDITOR

#include "renderer/core/vulkan_common.hpp"
#include "renderer/fwd.hpp"
#include "renderer/pass_names.hpp"
#include "renderer/passes.hpp"
#include "renderer/passes/debug/gizmo_geometry.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"

#include <glm/glm.hpp>
#include <memory>
#include <utility>
#include <vector>

struct ImGuiContext;

namespace renderer {
class VulkanCore;
class GizmoDrawExchange;

/**
 * @brief Draws the editor's transform gizmo, as handed over through EditorViewport::setGizmoDrawList().
 *
 * An overlay pass at output resolution, after upscaling, so line widths are
 * in the same pixels the editor picks in. It tests against the scene depth
 * and writes none:
 * - first where the gizmo is hidden, stippled and faded
 * - then where it is in front, solid
 *
 * Lines are widened in gizmo.slang, triangles drawn farthest first so solids
 * need no depth of their own, and labels drawn with ImGui in the pass's own
 * context. Registered by the renderer only in the editor.
 *
 * Turning the pass off (`renderer.pass.Gizmo false` in the console) hides the
 * gizmo entirely: the editor keeps handing the list to this pass and draws no
 * debug-line fallback, since EditorViewport::supportsGizmoPass() follows
 * whether the pipelines built, not whether the pass is enabled.
 */
class GizmoPass : public IRenderPass {
public:
	/**
	 * @brief Builds the pipelines and the label font.
	 * @param core          The Vulkan core.
	 * @param color_format  Output colour format.
	 * @param depth_format  Scene depth format the overlays test against.
	 * @param extent        Output size when built; the viewport is dynamic.
	 * @param exchange      Where the editor viewport publishes the gizmo. Marked ready once the shader loads.
	 */
	GizmoPass(
	    const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent,
	    std::shared_ptr<GizmoDrawExchange> exchange
	);
	~GizmoPass() override;

	GizmoPass(const GizmoPass&) = delete;
	auto operator=(const GizmoPass&) -> GizmoPass& = delete;

	[[nodiscard]]
	auto stage() const -> RenderStage override {
		return RenderStage::overlay;
	}

	void update(uint32_t frame_index, float dt) override;
	void record(vk::CommandBuffer cmd, uint32_t frame_index, uint32_t image_index) override;

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return pass_names::k_gizmo;
	}

private:
	/// Matches `GizmoPush` in gizmo.slang.
	struct PushConstants {
		glm::mat4 view_projection {1.0f};
		glm::vec4 eye {0.0f};
		glm::vec4 forward {0.0f, 0.0f, -1.0f, 0.0f};
		glm::vec2 viewport {1.0f};
		float occluded = 0.0f;
		float pad0 = 0.0f;
	};

	struct VertexBuffer {
		vma::raii::Buffer buffer = nullptr;
		void* mapped = nullptr;
		vk::DeviceSize capacity_bytes = 0;
	};

	struct FrameDraw {
		VertexBuffer lines;
		VertexBuffer triangles;
		uint32_t line_vertices = 0;
		uint32_t triangle_vertices = 0;
		PushConstants push;
		bool labels = false;
	};

	void createPipelines(const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent);
	void initImGui(const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format);
	/// True when all four pipelines built, the only time the editor may drop its debug-line fallback.
	[[nodiscard]]
	auto pipelinesReady() const -> bool;
	void upload(VertexBuffer& buffer, const void* data, vk::DeviceSize bytes, const char* debug_name);
	void drawLabels(const editor::GizmoDrawList& list, const PushConstants& push, float dt);

	const renderer::VulkanCore* m_core = nullptr;
	std::shared_ptr<GizmoDrawExchange> m_exchange;

	ShaderLayout m_layout;
	VulkanPipeline m_lines_hidden;
	VulkanPipeline m_lines_visible;
	VulkanPipeline m_triangles_hidden;
	VulkanPipeline m_triangles_visible;

	std::vector<FrameDraw> m_frames;
	std::vector<gizmo_geometry::LineVertex> m_line_scratch;
	std::vector<gizmo_geometry::TriangleVertex> m_triangle_scratch;
	std::vector<std::pair<float, size_t>> m_sort_scratch;

	ImGuiContext* m_imgui = nullptr;
	std::vector<uint8_t> m_font_data;
	bool m_imgui_ready = false;
};

}

#endif
