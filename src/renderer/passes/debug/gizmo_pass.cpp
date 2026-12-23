#ifndef VOXEL_NO_EDITOR

#include "renderer/passes/debug/gizmo_pass.hpp"

#include "renderer/core/vulkan_core.hpp"
#include "renderer/passes/debug/gizmo_draw_exchange.hpp"
#include "renderer/shaders/shader_cache.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>
#include <tracy/Tracy.hpp>

namespace renderer {
namespace {

constexpr auto k_shader = "core://Mafia Voxels/shaders/gizmo.slang";
constexpr auto k_font = "core://Mafia Voxels/fonts/FiraCodeNerdFont-Regular.ttf";
constexpr float k_font_size = 15.0f;
constexpr float k_label_rounding = 8.0f;
// editor palette Bg2 and Text
constexpr ImU32 k_label_background = IM_COL32(0x1f, 0x1d, 0x1e, 0xff);
constexpr ImU32 k_label_text = IM_COL32(0xfa, 0xfa, 0xfa, 0xff);

auto lineBinding() -> vk::VertexInputBindingDescription {
	return {0, sizeof(gizmo_geometry::LineVertex), vk::VertexInputRate::eVertex};
}

auto lineAttributes() -> std::vector<vk::VertexInputAttributeDescription> {
	using V = gizmo_geometry::LineVertex;
	return {
	  {0, 0,    vk::Format::eR32G32B32Sfloat, offsetof(V,      a)},
	  {1, 0,    vk::Format::eR32G32B32Sfloat, offsetof(V,      b)},
	  {2, 0, vk::Format::eR32G32B32A32Sfloat, offsetof(V,  color)},
	  {3, 0, vk::Format::eR32G32B32A32Sfloat, offsetof(V, params)},
	};
}

auto triangleBinding() -> vk::VertexInputBindingDescription {
	return {0, sizeof(gizmo_geometry::TriangleVertex), vk::VertexInputRate::eVertex};
}

auto triangleAttributes() -> std::vector<vk::VertexInputAttributeDescription> {
	using V = gizmo_geometry::TriangleVertex;
	return {
	  {0, 0,    vk::Format::eR32G32B32Sfloat, offsetof(V, position)},
	  {1, 0,    vk::Format::eR32G32B32Sfloat, offsetof(V,   normal)},
	  {2, 0, vk::Format::eR32G32B32A32Sfloat, offsetof(V,    color)},
	};
}

}

GizmoPass::GizmoPass(
    const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent,
    std::shared_ptr<GizmoDrawExchange> exchange
)
    : m_core(&core),
      m_exchange(std::move(exchange)),
      m_frames(VulkanRenderer::k_frames_in_flight) {
	ZoneScoped;
	createPipelines(core, color_format, depth_format, extent);
	initImGui(core, color_format, depth_format);
}

GizmoPass::~GizmoPass() {
	if (m_exchange) {
		m_exchange->setReady(false);
	}
	if (m_imgui_ready) {
		ImGuiContext* previous = ImGui::GetCurrentContext();
		ImGui::SetCurrentContext(m_imgui);
		ImGui_ImplVulkan_Shutdown();
		ImGui::DestroyContext(m_imgui);
		ImGui::SetCurrentContext(previous == m_imgui ? nullptr : previous);
	}
}

void GizmoPass::createPipelines(
    const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent
) {
	ZoneScoped;
	const auto uid = assets::resolveURI(k_shader);
	const auto shader = uid.has_value() ? ShaderCache::get().acquire(*uid) : nullptr;
	if (!shader) {
		TOAST_ERROR("Render", "GizmoPass shader {} unavailable, the editor falls back to debug lines", k_shader);
		return;
	}
	m_layout.rebuild(core, shader->reflection, "GizmoPass");

	VulkanPipeline::Config base;
	base.pipeline_type = VulkanPipeline::PipelineType::graphics;
	base.color_format = color_format;
	base.depth_format = depth_format;
	base.extent = extent;
	base.shader_spirv = shader->spirv;
	base.pipeline_layout = *m_layout.getPipelineLayout();
	base.topology = vk::PrimitiveTopology::eTriangleList;
	// plane squares are one-sided and show from both sides
	base.cull_mode = vk::CullModeFlagBits::eNone;
	base.depth_test = true;
	base.depth_write = false;
	base.blend_enable = true;
	base.blend_preset = VulkanPipeline::BlendPreset::alpha;

	// hidden: the gizmo is farther than the scene; reversed-Z makes farther the smaller depth
	constexpr vk::CompareOp k_hidden = depth::k_reversed_z ? vk::CompareOp::eLess : vk::CompareOp::eGreater;
	constexpr vk::CompareOp k_visible = depth::k_closer_or_equal;

	VulkanPipeline::Config lines = base;
	lines.vertex_entry = "lineVertex";
	lines.fragment_entry = "lineFragment";
	lines.vertex_bindings = {lineBinding()};
	lines.vertex_attributes = lineAttributes();

	VulkanPipeline::Config triangles = base;
	triangles.vertex_entry = "triangleVertex";
	triangles.fragment_entry = "triangleFragment";
	triangles.vertex_bindings = {triangleBinding()};
	triangles.vertex_attributes = triangleAttributes();

	lines.debug_name = "GizmoPass Lines Hidden";
	lines.depth_compare = k_hidden;
	m_lines_hidden.rebuild(core, lines);
	lines.debug_name = "GizmoPass Lines Visible";
	lines.depth_compare = k_visible;
	m_lines_visible.rebuild(core, lines);

	triangles.debug_name = "GizmoPass Triangles Hidden";
	triangles.depth_compare = k_hidden;
	m_triangles_hidden.rebuild(core, triangles);
	triangles.debug_name = "GizmoPass Triangles Visible";
	triangles.depth_compare = k_visible;
	m_triangles_visible.rebuild(core, triangles);

	if (m_exchange) {
		m_exchange->setReady(pipelinesReady());
	}
	if (!pipelinesReady()) {
		TOAST_ERROR("Render", "GizmoPass pipelines failed to build, the editor falls back to debug lines");
	}
}

auto GizmoPass::pipelinesReady() const -> bool {
	return m_lines_hidden.isReady() && m_lines_visible.isReady() && m_triangles_hidden.isReady() && m_triangles_visible.isReady();
}

void GizmoPass::initImGui(const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format) {
	ZoneScoped;
	IMGUI_CHECKVERSION();
	ImGuiContext* previous = ImGui::GetCurrentContext();
	m_imgui = ImGui::CreateContext();
	ImGui::SetCurrentContext(m_imgui);
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.LogFilename = nullptr;
	io.BackendPlatformName = "toast_engine (gizmo)";
	io.BackendRendererName = "imgui_impl_vulkan";
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
	io.SetClipboardTextFn = nullptr;
	io.GetClipboardTextFn = nullptr;

	if (assets::isReady()) {
		if (auto bytes = assets::tryLoadBytes(k_font); bytes && !bytes->empty()) {
			m_font_data = std::move(*bytes);
			ImFontConfig config;
			config.FontDataOwnedByAtlas = false;
			if (io.Fonts->AddFontFromMemoryTTF(m_font_data.data(), static_cast<int>(m_font_data.size()), 0.0F, &config) == nullptr) {
				TOAST_WARN("Render", "Could not read the gizmo label font");
				m_font_data.clear();
			}
		} else {
			TOAST_WARN("Render", "{} is missing, gizmo labels use the built in font", k_font);
		}
	}

	const std::array<vk::Format, 1> color_formats {color_format};
	vk::PipelineRenderingCreateInfo rendering_ci {};
	rendering_ci.colorAttachmentCount = 1;
	rendering_ci.pColorAttachmentFormats = color_formats.data();
	rendering_ci.depthAttachmentFormat = depth_format;

	ImGui_ImplVulkan_InitInfo init_info {};
	init_info.ApiVersion = VK_API_VERSION_1_4;
	init_info.Instance = *core.getInstance();
	init_info.PhysicalDevice = *core.getPhysicalDevice();
	init_info.Device = *core.getDevice();
	init_info.QueueFamily = core.getGraphicsQueueFamilyIndex();
	init_info.Queue = core.getGraphicsQueue();
	init_info.DescriptorPoolSize = 8;
	init_info.MinImageCount = 2;
	init_info.ImageCount = VulkanRenderer::k_frames_in_flight;
	init_info.UseDynamicRendering = true;
	init_info.PipelineInfoMain.PipelineRenderingCreateInfo = static_cast<VkPipelineRenderingCreateInfo>(rendering_ci);

	m_imgui_ready = ImGui_ImplVulkan_Init(&init_info);
	if (!m_imgui_ready) {
		TOAST_ERROR("Render", "Failed to initialize the ImGui Vulkan backend; gizmo labels will not be drawn");
		ImGui::DestroyContext(m_imgui);
		m_imgui = nullptr;
	}
	ImGui::SetCurrentContext(previous);
}

void GizmoPass::upload(VertexBuffer& buffer, const void* data, vk::DeviceSize bytes, const char* debug_name) {
	if (bytes > buffer.capacity_bytes) {
		const vk::DeviceSize capacity = std::max<vk::DeviceSize>(bytes * 2, 64 * 1024);
		vk::BufferCreateInfo buffer_ci {};
		buffer_ci.size = capacity;
		buffer_ci.usage = vk::BufferUsageFlagBits::eVertexBuffer;

		vma::AllocationCreateInfo alloc_ci {};
		alloc_ci.usage = vma::MemoryUsage::eAuto;
		alloc_ci.flags = vma::AllocationCreateFlagBits::eMapped | vma::AllocationCreateFlagBits::eHostAccessSequentialWrite;

		// this frame slot's fence was waited on before update(), so the old buffer is idle
		buffer.buffer = m_core->getAllocator().createBuffer(buffer_ci, alloc_ci);
		buffer.capacity_bytes = capacity;
		buffer.mapped = buffer.buffer.getAllocation().getInfo().pMappedData;
		setDebugName(*m_core, *buffer.buffer, debug_name);
	}
	std::memcpy(buffer.mapped, data, bytes);
	buffer.buffer.getAllocation().flush(0, bytes);
}

void GizmoPass::update(uint32_t frame_index, float dt) {
	ZoneScoped;
	if (frame_index >= m_frames.size()) {
		return;
	}
	FrameDraw& draw = m_frames[frame_index];
	draw.line_vertices = 0;
	draw.triangle_vertices = 0;
	draw.labels = false;
	if (!m_exchange || !pipelinesReady()) {
		return;
	}

	// always taken, so a list left from before a capture frame never comes back stale
	const editor::GizmoDrawList& list = m_exchange->acquire();
	const auto* frame = VulkanRenderer::instance->renderingFrame();
	if (frame == nullptr || frame->probe_capture_index >= 0 || frame->irradiance_capture_index >= 0 ||
	    frame->output_extent.x < 1.0f || frame->output_extent.y < 1.0f) {
		return;
	}
	if (list.lines.empty() && list.triangles.empty() && list.labels.empty()) {
		return;
	}

	const FrameUBO& camera = frame->frame_data;
	// a perspective projection carries -1 into w, an orthographic one none
	const bool orthographic = std::abs(camera.projection[2][3]) < 0.5f;
	const glm::vec3 forward = -glm::normalize(glm::vec3(camera.view[0][2], camera.view[1][2], camera.view[2][2]));

	PushConstants& push = draw.push;
	push.view_projection = camera.view_projection;
	push.eye = glm::vec4(camera.camera_position, orthographic ? 1.0f : 0.0f);
	push.forward = glm::vec4(forward, 0.0f);
	push.viewport = frame->output_extent;

	gizmo_geometry::buildLines(list.lines, m_line_scratch);
	if (!m_line_scratch.empty()) {
		upload(draw.lines, m_line_scratch.data(), m_line_scratch.size() * sizeof(gizmo_geometry::LineVertex), "GizmoPass Lines");
		draw.line_vertices = static_cast<uint32_t>(m_line_scratch.size());
	}
	gizmo_geometry::buildTriangles(
	    list.triangles, camera.camera_position, forward, orthographic, m_triangle_scratch, m_sort_scratch
	);
	if (!m_triangle_scratch.empty()) {
		upload(
		    draw.triangles,
		    m_triangle_scratch.data(),
		    m_triangle_scratch.size() * sizeof(gizmo_geometry::TriangleVertex),
		    "GizmoPass Triangles"
		);
		draw.triangle_vertices = static_cast<uint32_t>(m_triangle_scratch.size());
	}

	if (m_imgui_ready && !list.labels.empty()) {
		drawLabels(list, push, dt);
		draw.labels = true;
	}
}

void GizmoPass::drawLabels(const editor::GizmoDrawList& list, const PushConstants& push, float dt) {
	ZoneScoped;
	ImGui::SetCurrentContext(m_imgui);
	ImGuiIO& io = ImGui::GetIO();
	io.DisplaySize = ImVec2(push.viewport.x, push.viewport.y);
	io.DeltaTime = std::max(dt, 0.0001F);

	ImGui_ImplVulkan_NewFrame();
	ImGui::NewFrame();
	ImFont* font = ImGui::GetFont();
	ImDrawList* draw_list = ImGui::GetForegroundDrawList();
	for (const editor::GizmoLabel& label : list.labels) {
		if (label.text.empty()) {
			continue;
		}
		const ImVec2 size = font->CalcTextSizeA(k_font_size, FLT_MAX, 0.0F, label.text.c_str());
		const auto box = gizmo_geometry::labelBox(push.view_projection, push.viewport, label, {size.x, size.y});
		if (!box) {
			continue;
		}
		// whole pixels keep the text crisp
		const glm::vec2 min = glm::round(box->min);
		const glm::vec2 offset = min - box->min;
		draw_list->AddRectFilled(
		    ImVec2(min.x, min.y), ImVec2(box->max.x + offset.x, box->max.y + offset.y), k_label_background, k_label_rounding
		);
		draw_list->AddText(
		    font, k_font_size, ImVec2(box->text.x + offset.x, box->text.y + offset.y), k_label_text, label.text.c_str()
		);
	}
	ImGui::Render();
}

void GizmoPass::record(vk::CommandBuffer cmd, uint32_t frame_index, uint32_t image_index) {
	ZoneScoped;
	(void)image_index;
	if (frame_index >= m_frames.size()) {
		return;
	}
	FrameDraw& draw = m_frames[frame_index];
	if (draw.line_vertices == 0 && draw.triangle_vertices == 0 && !draw.labels) {
		return;
	}

	const vk::PipelineLayout layout = *m_layout.getPipelineLayout();
	const auto draw_with = [&](const VulkanPipeline& pipeline, const VertexBuffer& buffer, uint32_t count, float occluded) {
		if (count == 0 || !pipeline.isReady()) {
			return;
		}
		PushConstants push = draw.push;
		push.occluded = occluded;
		cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline.getPipeline());
		cmd.pushConstants(layout, vk::ShaderStageFlagBits::eAll, 0, sizeof(PushConstants), &push);
		cmd.bindVertexBuffers(0, std::array<vk::Buffer, 1> {*buffer.buffer}, std::array<vk::DeviceSize, 1> {0});
		cmd.draw(count, 1, 0, 0);
	};

	// behind the scene first, then in front; lines under the heads and squares
	draw_with(m_lines_hidden, draw.lines, draw.line_vertices, 1.0f);
	draw_with(m_triangles_hidden, draw.triangles, draw.triangle_vertices, 1.0f);
	draw_with(m_lines_visible, draw.lines, draw.line_vertices, 0.0f);
	draw_with(m_triangles_visible, draw.triangles, draw.triangle_vertices, 0.0f);

	if (draw.labels && m_imgui_ready) {
		ImGui::SetCurrentContext(m_imgui);
		if (ImDrawData* draw_data = ImGui::GetDrawData(); draw_data != nullptr) {
			ImGui_ImplVulkan_RenderDrawData(draw_data, cmd);
		}
		// ImGui leaves its last clip rect as the scissor, and the overlays after this one draw full screen;
		// the renderer began this scope at the output target's extent, which can differ from the frame snapshot on a resize
		const vk::Extent2D extent = VulkanRenderer::instance->getOutputTarget().getExtent();
		cmd.setViewport(
		    0, std::array {vk::Viewport(0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f)}
		);
		cmd.setScissor(0, std::array {vk::Rect2D({0, 0}, extent)});
	}
}

}

#endif
