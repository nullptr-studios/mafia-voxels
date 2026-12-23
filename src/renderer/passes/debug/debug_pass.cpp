#if defined(TOAST_DEV_TOOLS)

#include "renderer/passes/debug/debug_pass.hpp"

#include "renderer/core/vulkan_core.hpp"
#include "renderer/core/vulkan_debug.hpp"
#include "renderer/debug/voxel_debug.hpp"
#include "renderer/debug_windows.hpp"
#include "renderer/lighting/clustered_lighting_constants.hpp"
#include "renderer/passes/debug/perf_export.hpp"
#include "renderer/passes/debug/perf_window.hpp"
#include "renderer/passes/geometry/skinning_pass.hpp"
#include "renderer/passes/lighting/cluster_lighting_pass.hpp"
#include "renderer/passes/lighting/environment_pass.hpp"
#include "renderer/passes/lighting/shadow_pass.hpp"
#include "renderer/raytracing/ray_tracing_scene.hpp"
#include "renderer/raytracing/skinned_blas_pool.hpp"
#include "renderer/resources/vulkan_mesh.hpp"
#include "renderer/resources/vulkan_texture.hpp"
#include "renderer/shaders/shader_cache.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <string>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>
#include <toast/run_mode.hpp>
#include <toast/window/window_events.hpp>
#include <tracy/Tracy.hpp>

namespace renderer {

namespace {

constexpr std::array<GizmoHandle, 3> k_axis_handles {GizmoHandle::axis_x, GizmoHandle::axis_y, GizmoHandle::axis_z};

const std::array<glm::vec4, 3> k_axis_colors {
  glm::vec4 {  1.0f, 0.086f, 0.349f, 1.0f},
   glm::vec4 {  0.0f,   1.0f, 0.251f, 1.0f},
   glm::vec4 {0.161f, 0.678f,   1.0f, 1.0f}
};

void appendBox(std::vector<debug::Vertex>& out, glm::vec3 min, glm::vec3 max, glm::vec4 color) {
	const std::array<glm::vec3, 8> v {
	  glm::vec3 {min.x, min.y, min.z},
	  glm::vec3 {max.x, min.y, min.z},
	  glm::vec3 {max.x, max.y, min.z},
	  glm::vec3 {min.x, max.y, min.z},
	  glm::vec3 {min.x, min.y, max.z},
	  glm::vec3 {max.x, min.y, max.z},
	  glm::vec3 {max.x, max.y, max.z},
	  glm::vec3 {min.x, max.y, max.z},
	};

	static constexpr std::array<std::array<int, 4>, 6> faces {
	  {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7}, {1, 5, 6, 2}, {4, 5, 1, 0}, {3, 2, 6, 7}}
	};

	for (const auto& f : faces) {
		out.push_back({v[f[0]], color});
		out.push_back({v[f[1]], color});
		out.push_back({v[f[2]], color});
		out.push_back({v[f[0]], color});
		out.push_back({v[f[2]], color});
		out.push_back({v[f[3]], color});
	}
}

// for the gizmos for resizing volumes
void appendSphere(std::vector<debug::Vertex>& out, float radius, int rings, int segments, glm::vec4 color) {
	const auto point = [&](int ring, int segment) {
		const float polar = glm::pi<float>() * static_cast<float>(ring) / static_cast<float>(rings);
		const float azimuth = glm::two_pi<float>() * static_cast<float>(segment) / static_cast<float>(segments);
		return glm::vec3(std::sin(polar) * std::cos(azimuth), std::sin(polar) * std::sin(azimuth), std::cos(polar)) * radius;
	};
	for (int ring = 0; ring < rings; ++ring) {
		for (int segment = 0; segment < segments; ++segment) {
			const glm::vec3 a = point(ring, segment);
			const glm::vec3 b = point(ring + 1, segment);
			const glm::vec3 c = point(ring + 1, segment + 1);
			const glm::vec3 d = point(ring, segment + 1);
			out.push_back({a, color});
			out.push_back({b, color});
			out.push_back({c, color});
			out.push_back({a, color});
			out.push_back({c, color});
			out.push_back({d, color});
		}
	}
}

void appendShaftAlongAxis(std::vector<debug::Vertex>& out, int axis, float length, float half_size, glm::vec4 color) {
	glm::vec3 min {-half_size, -half_size, -half_size};
	glm::vec3 max {half_size, half_size, half_size};
	min[axis] = 0.0f;
	max[axis] = length;
	appendBox(out, min, max, color);
}

void appendPyramidAlongAxis(
    std::vector<debug::Vertex>& out, int axis, float base_pos, float apex_pos, float half_size, glm::vec4 color
) {
	const int u = (axis + 1) % 3;
	const int w = (axis + 2) % 3;

	auto make = [&](float main, float along_u, float along_w) {
		glm::vec3 p {0.0f, 0.0f, 0.0f};
		p[axis] = main;
		p[u] = along_u;
		p[w] = along_w;
		return p;
	};

	const glm::vec3 apex = make(apex_pos, 0.0f, 0.0f);
	const std::array<glm::vec3, 4> base {
	  make(base_pos, half_size, half_size),
	  make(base_pos, half_size, -half_size),
	  make(base_pos, -half_size, -half_size),
	  make(base_pos, -half_size, half_size),
	};

	for (int i = 0; i < 4; ++i) {
		const int j = (i + 1) % 4;
		out.push_back({apex, color});
		out.push_back({base[i], color});
		out.push_back({base[j], color});
	}

	out.push_back({base[0], color});
	out.push_back({base[2], color});
	out.push_back({base[1], color});
	out.push_back({base[0], color});
	out.push_back({base[3], color});
	out.push_back({base[2], color});
}

void appendQuad(std::vector<debug::Vertex>& out, int axis, float offset, float size, glm::vec4 color) {
	const int u = (axis + 1) % 3;
	const int w = (axis + 2) % 3;

	auto make = [&](float along_u, float along_w) {
		glm::vec3 p {0.0f, 0.0f, 0.0f};
		p[u] = along_u;
		p[w] = along_w;
		return p;
	};

	const glm::vec3 a = make(offset, offset);
	const glm::vec3 b = make(offset + size, offset);
	const glm::vec3 c = make(offset + size, offset + size);
	const glm::vec3 d = make(offset, offset + size);

	out.push_back({a, color});
	out.push_back({b, color});
	out.push_back({c, color});
	out.push_back({a, color});
	out.push_back({c, color});
	out.push_back({d, color});
}

void appendRing(std::vector<debug::Vertex>& out, int axis, float radius, float thickness, int segments, glm::vec4 color) {
	const int u = (axis + 1) % 3;
	const int w = (axis + 2) % 3;
	const float inner = radius - (thickness * 0.5f);
	const float outer = radius + (thickness * 0.5f);

	auto make = [&](float r, float angle) {
		glm::vec3 p {0.0f, 0.0f, 0.0f};
		p[u] = r * std::cos(angle);
		p[w] = r * std::sin(angle);
		return p;
	};

	for (int i = 0; i < segments; ++i) {
		const float a0 = (static_cast<float>(i) / static_cast<float>(segments)) * glm::two_pi<float>();
		const float a1 = (static_cast<float>(i + 1) / static_cast<float>(segments)) * glm::two_pi<float>();

		const glm::vec3 i0 = make(inner, a0);
		const glm::vec3 o0 = make(outer, a0);
		const glm::vec3 i1 = make(inner, a1);
		const glm::vec3 o1 = make(outer, a1);

		out.push_back({i0, color});
		out.push_back({o0, color});
		out.push_back({o1, color});
		out.push_back({i0, color});
		out.push_back({o1, color});
		out.push_back({i1, color});
	}
}

}    // namespace

namespace {

auto acquireShader(std::string_view uri) -> std::shared_ptr<const ShaderCache::Entry> {
	const auto uid = assets::resolveURI(uri);
	if (!uid.has_value()) {
		TOAST_ERROR("Render", "DebugPass shader not found in the asset manifest: {}", uri);
		return nullptr;
	}
	return ShaderCache::get().acquire(*uid);
}

}

DebugPass::DebugPass(
    const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent,
    const ClusterLightingPass* cluster_lighting_pass
)
    : m_cluster_lighting_pass(cluster_lighting_pass) {
	ZoneScoped;
	const auto shape_shader = acquireShader("core://Mafia Voxels/shaders/debug_shape.slang");
	if (!shape_shader) {
		TOAST_ERROR("Render", "DebugPass has no usable shaders, the pass will draw nothing");
		return;
	}
	m_shader_layout.rebuild(core, shape_shader->reflection, "DebugPass");

	const vk::VertexInputBindingDescription debug_vertex_binding(0, sizeof(debug::Vertex), vk::VertexInputRate::eVertex);
	const std::vector<vk::VertexInputAttributeDescription> debug_vertex_attributes {
	  vk::VertexInputAttributeDescription(0, 0, vk::Format::eR32G32B32Sfloat, offsetof(debug::Vertex, position)),
	  vk::VertexInputAttributeDescription(1, 0, vk::Format::eR32G32B32A32Sfloat, offsetof(debug::Vertex, color)),
	};

	if (shape_shader) {
		VulkanPipeline::Config config;
		config.pipeline_type = VulkanPipeline::PipelineType::graphics;
		config.debug_name = "DebugPass Lines";
		config.color_format = color_format;
		config.depth_format = depth_format;
		config.extent = extent;
		config.shader_spirv = shape_shader->spirv;
		config.pipeline_layout = *m_shader_layout.getPipelineLayout();
		config.vertex_bindings = {debug_vertex_binding};
		config.vertex_attributes = debug_vertex_attributes;
		config.topology = vk::PrimitiveTopology::eLineList;
		config.cull_mode = vk::CullModeFlagBits::eNone;
		config.depth_test = true;
		config.depth_write = false;
		config.blend_enable = true;
		m_line_pipeline.rebuild(core, config);
		config.debug_name = "DebugPass Fill";
		config.topology = vk::PrimitiveTopology::eTriangleList;
		m_fill_pipeline.rebuild(core, config);
	}

	if (shape_shader) {
		VulkanPipeline::Config config;
		config.pipeline_type = VulkanPipeline::PipelineType::graphics;
		config.debug_name = "DebugPass Gizmo";
		config.color_format = color_format;
		config.depth_format = depth_format;
		config.extent = extent;
		config.shader_spirv = shape_shader->spirv;
		config.pipeline_layout = *m_shader_layout.getPipelineLayout();
		config.vertex_bindings = {debug_vertex_binding};
		config.vertex_attributes = debug_vertex_attributes;
		config.topology = vk::PrimitiveTopology::eTriangleList;
		config.cull_mode = vk::CullModeFlagBits::eNone;
		config.depth_test = false;
		config.depth_write = false;
		config.blend_enable = false;
		m_gizmo_pipeline.rebuild(core, config);
	}

	if (shape_shader) {
		VulkanPipeline::Config config;
		config.pipeline_type = VulkanPipeline::PipelineType::graphics;
		config.debug_name = "DebugPass Mesh";
		config.color_format = color_format;
		config.depth_format = depth_format;
		config.extent = extent;
		config.shader_spirv = shape_shader->spirv;
		config.pipeline_layout = *m_shader_layout.getPipelineLayout();
		config.vertex_entry = "vertexMesh";
		config.fragment_entry = "fragmentMesh";
		config.vertex_bindings = {vertexBindingDescription()};
		const auto mesh_attributes = vertexAttributeDescriptions();
		config.vertex_attributes = {mesh_attributes[0], mesh_attributes[1], mesh_attributes[4]};
		config.topology = vk::PrimitiveTopology::eTriangleList;
		config.cull_mode = vk::CullModeFlagBits::eBack;
		config.depth_test = true;
		config.depth_write = true;
		config.blend_enable = false;
		m_mesh_pipeline.rebuild(core, config);
	}

	createResources(core);
	createBillboardResources(core, color_format, depth_format, extent);
	initImGui(core, color_format, depth_format);
}

DebugPass::~DebugPass() {
	if (m_imgui_ready) {
		ImGui::SetCurrentContext(m_imgui_context);
		ImGui_ImplVulkan_Shutdown();
		ImGui::DestroyContext(m_imgui_context);
	}
}

namespace {

auto sdlKeyToImGuiKey(int32_t key) -> ImGuiKey {
	constexpr int32_t k_scancode_mask = 1 << 30;

	if (key >= 'a' && key <= 'z') {
		return static_cast<ImGuiKey>(ImGuiKey_A + (key - 'a'));
	}
	if (key >= '0' && key <= '9') {
		return static_cast<ImGuiKey>(ImGuiKey_0 + (key - '0'));
	}

	switch (key) {
		case 32: return ImGuiKey_Space;
		case 13: return ImGuiKey_Enter;
		case 27: return ImGuiKey_Escape;
		case 8: return ImGuiKey_Backspace;
		case 9: return ImGuiKey_Tab;
		case 127: return ImGuiKey_Delete;
		default: break;
	}

	if ((key & k_scancode_mask) != 0) {
		switch (key & ~k_scancode_mask) {
			case 79: return ImGuiKey_RightArrow;
			case 80: return ImGuiKey_LeftArrow;
			case 81: return ImGuiKey_DownArrow;
			case 82: return ImGuiKey_UpArrow;
			case 225: return ImGuiKey_LeftShift;
			case 229: return ImGuiKey_RightShift;
			case 224: return ImGuiKey_LeftCtrl;
			case 228: return ImGuiKey_RightCtrl;
			case 226: return ImGuiKey_LeftAlt;
			case 230: return ImGuiKey_RightAlt;
			case 58: return ImGuiKey_F1;
			case 59: return ImGuiKey_F2;
			case 60: return ImGuiKey_F3;
			case 61: return ImGuiKey_F4;
			case 62: return ImGuiKey_F5;
			case 63: return ImGuiKey_F6;
			case 64: return ImGuiKey_F7;
			case 65: return ImGuiKey_F8;
			case 66: return ImGuiKey_F9;
			case 67: return ImGuiKey_F10;
			case 68: return ImGuiKey_F11;
			case 69: return ImGuiKey_F12;
			default: break;
		}
	}

	return ImGuiKey_None;
}

auto clusterHeatmapColorImGui(uint32_t light_count) -> ImVec4 {
	constexpr float k_heatmap_max_lights = 8.0f;
	const float t = std::clamp(static_cast<float>(light_count) / k_heatmap_max_lights, 0.0f, 1.0f);

	const ImVec4 c0(0.0f, 0.0f, 1.0f, 1.0f);
	const ImVec4 c1(0.0f, 1.0f, 0.0f, 1.0f);
	const ImVec4 c2(1.0f, 1.0f, 0.0f, 1.0f);
	const ImVec4 c3(1.0f, 0.0f, 0.0f, 1.0f);

	auto lerp = [](const ImVec4& a, const ImVec4& b, float u) {
		return ImVec4(a.x + ((b.x - a.x) * u), a.y + ((b.y - a.y) * u), a.z + ((b.z - a.z) * u), 1.0f);
	};

	if (t < 0.333f) {
		return lerp(c0, c1, t / 0.333f);
	}
	if (t < 0.667f) {
		return lerp(c1, c2, (t - 0.333f) / 0.334f);
	}
	return lerp(c2, c3, (t - 0.667f) / 0.333f);
}

}    // namespace

void DebugPass::update(uint32_t frame_index, float dt) {
	ZoneScoped;
	const auto* frame = VulkanRenderer::instance->renderingFrame();
	if (frame == nullptr || frame_index >= m_line_vertex_buffers.size()) {
		return;
	}

	perf_export::tick(dt);

	if (m_imgui_ready) {
		ImGui::SetCurrentContext(m_imgui_context);
		ImGuiIO& io = ImGui::GetIO();
		const auto& input = frame->imgui_input;

		io.DisplaySize = ImVec2(frame->output_extent.x, frame->output_extent.y);
		io.DeltaTime = std::max(dt, 0.0001f);

		if (input.mouse_pos.x >= 0.0f && input.mouse_pos.y >= 0.0f) {
			io.AddMousePosEvent(input.mouse_pos.x, input.mouse_pos.y);
		} else {
			io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		}
		for (size_t i = 0; i < input.mouse_down.size(); ++i) {
			io.AddMouseButtonEvent(static_cast<int>(i), input.mouse_down[i]);
		}
		if (input.mouse_wheel_x != 0.0f || input.mouse_wheel_y != 0.0f) {
			io.AddMouseWheelEvent(input.mouse_wheel_x, input.mouse_wheel_y);
		}
		for (const auto& key_event : input.key_events) {
			const ImGuiKey imgui_key = sdlKeyToImGuiKey(key_event.key);
			if (imgui_key != ImGuiKey_None) {
				io.AddKeyEvent(imgui_key, key_event.down);
			}
		}
		for (const uint32_t codepoint : input.char_events) {
			io.AddInputCharacter(codepoint);
		}

		ImGui_ImplVulkan_NewFrame();
		ImGui::NewFrame();

		const bool hidden = VulkanRenderer::instance->debugOverlayHidden();
		const bool show_windows = !hidden && VulkanRenderer::instance->debugWindowsVisible();

		const bool capture_mouse = show_windows && io.WantCaptureMouse;
		const bool capture_keyboard = show_windows && io.WantCaptureKeyboard;
		if (capture_mouse != m_capture_mouse || capture_keyboard != m_capture_keyboard) {
			m_capture_mouse = capture_mouse;
			m_capture_keyboard = capture_keyboard;
			event::send<event::DebugOverlayCapture>(capture_mouse, capture_keyboard);
		}

		if (show_windows) {
			if (!m_perf) {
				m_perf = std::make_unique<PerfWindow>();
			}
			m_perf->draw();
		}

		if (show_windows) {
			drawDebugWindows(ImGui::GetCurrentContext());
		}

		if (!m_voxels) {
			m_voxels = std::make_unique<voxel_debug::Monitor>();
		}
		m_voxels->update(*frame);

		if (show_windows) {
			m_voxels->drawOverlay(*frame);
		}

		if (!hidden && frame->render_mode == 1 && m_cluster_lighting_pass != nullptr) {
			m_cluster_lighting_pass->requestGridReadback();

			const auto counts = m_cluster_lighting_pass->getClusterLightGridCounts(frame_index);
			if (!counts.empty()) {
				using namespace clustered_lighting;

				ImDrawList* draw_list = ImGui::GetForegroundDrawList();
				const float cell_w = frame->output_extent.x / static_cast<float>(k_cluster_dim_x);
				const float cell_h = frame->output_extent.y / static_cast<float>(k_cluster_dim_y);

				for (uint32_t ty = 0; ty < k_cluster_dim_y; ++ty) {
					for (uint32_t tx = 0; tx < k_cluster_dim_x; ++tx) {
						uint32_t max_count = 0;
						for (uint32_t tz = 0; tz < k_cluster_dim_z; ++tz) {
							const uint32_t idx = tx + (ty * k_cluster_dim_x) + (tz * k_cluster_dim_x * k_cluster_dim_y);
							max_count = std::max(max_count, counts[idx]);
						}

						const ImVec2 cell_min(static_cast<float>(tx) * cell_w, static_cast<float>(ty) * cell_h);
						const ImVec2 cell_max(cell_min.x + cell_w, cell_min.y + cell_h);

						const ImVec4 heat = clusterHeatmapColorImGui(max_count);
						draw_list->AddRectFilled(cell_min, cell_max, ImGui::ColorConvertFloat4ToU32(ImVec4(heat.x, heat.y, heat.z, 0.30f)));
						draw_list->AddRect(cell_min, cell_max, IM_COL32(255, 255, 255, 50));

						const std::string label = std::format("{}", max_count);
						const ImVec2 text_size = ImGui::CalcTextSize(label.c_str());
						const ImVec2 text_pos(cell_min.x + ((cell_w - text_size.x) * 0.5f), cell_min.y + ((cell_h - text_size.y) * 0.5f));
						draw_list->AddText(ImVec2(text_pos.x + 1, text_pos.y + 1), IM_COL32(0, 0, 0, 200), label.c_str());
						draw_list->AddText(text_pos, IM_COL32(255, 255, 255, 255), label.c_str());
					}
				}
			}
		}

		ImGui::Render();
	}

	const auto& core = VulkanRenderer::instance->getCore();
	auto& fill_buffer = m_fill_vertex_buffers[frame_index];
	const auto& fill_vertices = frame->debug_triangle_vertices;
	m_fill_vertex_counts[frame_index] = static_cast<uint32_t>(fill_vertices.size());
	if (!fill_vertices.empty()) {
		ZoneScopedN("DebugPass::SortFill");

		const size_t triangle_count = fill_vertices.size() / 3;
		m_fill_sort_order.resize(triangle_count);
		m_fill_sort_depths.resize(triangle_count);

		const glm::mat4& view = frame->frame_data.view;
		for (size_t triangle = 0; triangle < triangle_count; ++triangle) {
			const size_t base = triangle * 3;
			const glm::vec3 center =
			    (fill_vertices[base].position + fill_vertices[base + 1].position + fill_vertices[base + 2].position) / 3.0f;
			m_fill_sort_order[triangle] = static_cast<uint32_t>(triangle);
			m_fill_sort_depths[triangle] = (view * glm::vec4(center, 1.0f)).z;
		}

		std::stable_sort(m_fill_sort_order.begin(), m_fill_sort_order.end(), [this](uint32_t a, uint32_t b) {
			return m_fill_sort_depths[a] < m_fill_sort_depths[b];
		});

		ensureLineCapacity(core, fill_buffer, fill_vertices.size());
		auto* destination = static_cast<debug::Vertex*>(fill_buffer.mapped);
		for (const uint32_t triangle : m_fill_sort_order) {
			std::memcpy(destination, &fill_vertices[static_cast<size_t>(triangle) * 3], 3 * sizeof(debug::Vertex));
			destination += 3;
		}
		fill_buffer.buffer.getAllocation().flush(0, fill_vertices.size() * sizeof(debug::Vertex));
	}
	auto& buffer = m_line_vertex_buffers[frame_index];
	const auto& vertices = frame->debug_line_vertices;

	m_line_vertex_counts[frame_index] = static_cast<uint32_t>(vertices.size());
	if (vertices.empty()) {
		return;
	}

	ensureLineCapacity(core, buffer, vertices.size());
	std::memcpy(buffer.mapped, vertices.data(), vertices.size() * sizeof(debug::Vertex));
	buffer.buffer.getAllocation().flush(0, vertices.size() * sizeof(debug::Vertex));
}

void DebugPass::record(vk::CommandBuffer cmd, uint32_t frame_index, uint32_t image_index) {
	ZoneScoped;
	(void)image_index;

	if (frame_index >= m_frame_descriptor_sets.size()) {
		TOAST_ERROR("Render", "Frame index {} out of bounds for descriptor sets", frame_index);
		return;
	}

	const auto* frame = VulkanRenderer::instance->renderingFrame();
	if (frame == nullptr) {
		return;
	}

	if (frame->probe_capture_index >= 0) {
		return;
	}

	cmd.bindDescriptorSets(
	    vk::PipelineBindPoint::eGraphics,
	    *m_shader_layout.getPipelineLayout(),
	    0,
	    std::array<vk::DescriptorSet, 1> {*m_frame_descriptor_sets[frame_index]},
	    {}
	);

	const uint32_t line_vertex_count = frame_index < m_line_vertex_counts.size() ? m_line_vertex_counts[frame_index] : 0;
	if (m_fill_vertex_counts[frame_index] > 0 && m_fill_pipeline.isReady()) {
		cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, m_fill_pipeline.getPipeline());
		const DrawPushConstants pc {glm::mat4(1.0f)};
		cmd.pushConstants(*m_shader_layout.getPipelineLayout(), vk::ShaderStageFlagBits::eAll, 0, sizeof(DrawPushConstants), &pc);
		cmd.bindVertexBuffers(
		    0, std::array<vk::Buffer, 1> {*m_fill_vertex_buffers[frame_index].buffer}, std::array<vk::DeviceSize, 1> {0}
		);
		cmd.draw(m_fill_vertex_counts[frame_index], 1, 0, 0);
	}
	if (line_vertex_count > 0 && m_line_pipeline.isReady()) {
		cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, m_line_pipeline.getPipeline());

		const DrawPushConstants pc {glm::mat4(1.0f)};
		cmd.pushConstants(*m_shader_layout.getPipelineLayout(), vk::ShaderStageFlagBits::eAll, 0, sizeof(DrawPushConstants), &pc);

		cmd.bindVertexBuffers(
		    0, std::array<vk::Buffer, 1> {*m_line_vertex_buffers[frame_index].buffer}, std::array<vk::DeviceSize, 1> {0}
		);
		cmd.draw(line_vertex_count, 1, 0, 0);
	}

	if (!frame->debug_meshes.empty() && m_mesh_pipeline.isReady()) {
		cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, m_mesh_pipeline.getPipeline());

		for (const auto& entry : frame->debug_meshes) {
			if (!entry.mesh.hasValue()) {
				continue;
			}

			const auto& gpu_mesh = entry.mesh->gpuMesh();
			if (!gpu_mesh.isReady() || gpu_mesh.getIndexCount() == 0) {
				continue;
			}

			DrawPushConstants pc {};
			pc.model = entry.model;
			pc.tint = entry.tint;
			cmd.pushConstants(*m_shader_layout.getPipelineLayout(), vk::ShaderStageFlagBits::eAll, 0, sizeof(DrawPushConstants), &pc);

			gpu_mesh.bind(cmd);
			cmd.drawIndexed(gpu_mesh.getIndexCount(), 1, 0, 0, 0);
		}
	}

	if (!frame->debug_billboards.empty() && m_billboard_pipeline.isReady() && frame_index < m_billboard_frame_sets.size()) {
		const auto& core = VulkanRenderer::instance->getCore();
		const vk::PipelineLayout layout = *m_billboard_layout.getPipelineLayout();

		cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, m_billboard_pipeline.getPipeline());
		cmd.bindDescriptorSets(
		    vk::PipelineBindPoint::eGraphics, layout, 0, std::array<vk::DescriptorSet, 1> {*m_billboard_frame_sets[frame_index]}, {}
		);

		vk::DescriptorSet bound_texture_set {};
		for (const auto& billboard : frame->debug_billboards) {
			if (!billboard.texture.hasValue()) {
				continue;
			}
			const auto& gpu_texture = billboard.texture->gpuTexture();
			if (!gpu_texture.isReady() || !gpu_texture.getView()) {
				continue;
			}

			const vk::DescriptorSet texture_set = billboardTextureSet(core, gpu_texture.getView());
			if (!texture_set) {
				continue;
			}
			if (texture_set != bound_texture_set) {
				cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout, 1, std::array {texture_set}, {});
				bound_texture_set = texture_set;
			}

			BillboardPushConstants pc {};
			pc.center_size = glm::vec4(billboard.position, billboard.size);
			pc.tint = billboard.tint;
			cmd.pushConstants(layout, vk::ShaderStageFlagBits::eAll, 0, sizeof(BillboardPushConstants), &pc);

			cmd.draw(6, 1, 0, 0);
		}

		// billboard layout is not compatible for set 0 so rebind the frame set
		cmd.bindDescriptorSets(
		    vk::PipelineBindPoint::eGraphics,
		    *m_shader_layout.getPipelineLayout(),
		    0,
		    std::array<vk::DescriptorSet, 1> {*m_frame_descriptor_sets[frame_index]},
		    {}
		);
	}

	if (!frame->debug_gizmo_instances.empty() && m_gizmo_pipeline.isReady() && m_gizmo_vertex_count > 0) {
		cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, m_gizmo_pipeline.getPipeline());
		cmd.bindVertexBuffers(0, std::array<vk::Buffer, 1> {*m_gizmo_vertex_buffer}, std::array<vk::DeviceSize, 1> {0});

		for (const auto& transform : frame->debug_gizmo_instances) {
			DrawPushConstants pc {};
			pc.model = transform;
			cmd.pushConstants(*m_shader_layout.getPipelineLayout(), vk::ShaderStageFlagBits::eAll, 0, sizeof(DrawPushConstants), &pc);
			cmd.draw(m_gizmo_vertex_count, 1, 0, 0);
		}
	}

	if (frame->transform_gizmo.visible && m_gizmo_pipeline.isReady()) {
		vk::Buffer buffer;
		const std::array<GizmoHandleRange, 7>* handles = nullptr;
		switch (frame->transform_gizmo.tool) {
			case GizmoTool::translate:
				buffer = *m_translate_gizmo_vertex_buffer;
				handles = &m_translate_gizmo_handles;
				break;
			case GizmoTool::rotate:
				buffer = *m_rotate_gizmo_vertex_buffer;
				handles = &m_rotate_gizmo_handles;
				break;
			case GizmoTool::scale:
				buffer = *m_scale_gizmo_vertex_buffer;
				handles = &m_scale_gizmo_handles;
				break;
			default: break;
		}

		if (handles != nullptr) {
			cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, m_gizmo_pipeline.getPipeline());
			cmd.bindVertexBuffers(0, std::array<vk::Buffer, 1> {buffer}, std::array<vk::DeviceSize, 1> {0});

			const glm::vec4 k_highlight {1.0f, 0.85f, 0.1f, 1.0f};

			for (size_t i = 0; i < handles->size(); ++i) {
				const auto& range = (*handles)[i];
				if (range.vertex_count == 0) {
					continue;
				}
				const auto handle = static_cast<GizmoHandle>(i);
				const bool is_active = handle == frame->transform_gizmo.active;
				const bool highlighted = handle == frame->transform_gizmo.hover || is_active;

				DrawPushConstants pc {};
				pc.model = frame->transform_gizmo.model;

				if (frame->transform_gizmo.tool == GizmoTool::scale && is_active) {
					glm::vec3 stretch {1.0f};
					if (handle == GizmoHandle::center) {
						stretch = glm::vec3(frame->transform_gizmo.drag_scale_factor);
					} else {
						const auto axis_index = static_cast<int>(handle) - static_cast<int>(GizmoHandle::axis_x);
						stretch[axis_index] = frame->transform_gizmo.drag_scale_factor;
					}
					pc.model = pc.model * glm::scale(glm::mat4(1.0f), stretch);
				}

				pc.tint = highlighted ? k_highlight : range.base_color;
				cmd.pushConstants(*m_shader_layout.getPipelineLayout(), vk::ShaderStageFlagBits::eAll, 0, sizeof(DrawPushConstants), &pc);
				cmd.draw(range.vertex_count, 1, range.first_vertex, 0);
			}
		}
	}

	if (frame->transform_gizmo.size_handle_count > 0 && m_gizmo_pipeline.isReady() && m_size_gizmo_vertex_count > 0) {
		const glm::vec4 k_highlight {1.0f, 0.85f, 0.1f, 1.0f};
		const glm::vec4 k_size_dot_color {0.0f, 1.0f, 0.251f, 1.0f};    // editor green, matching the collider

		cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, m_gizmo_pipeline.getPipeline());
		cmd.bindVertexBuffers(0, std::array<vk::Buffer, 1> {*m_size_gizmo_vertex_buffer}, std::array<vk::DeviceSize, 1> {0});

		for (uint32_t i = 0; i < frame->transform_gizmo.size_handle_count; ++i) {
			const auto& dot = frame->transform_gizmo.size_handles[i];
			const bool highlighted = dot.handle == frame->transform_gizmo.hover || dot.handle == frame->transform_gizmo.active;

			DrawPushConstants pc {};
			pc.model = glm::translate(glm::mat4(1.0f), dot.world_position) *
			           glm::scale(glm::mat4(1.0f), glm::vec3(frame->transform_gizmo.size_handle_scale));
			pc.tint = highlighted ? k_highlight : k_size_dot_color;

			cmd.pushConstants(*m_shader_layout.getPipelineLayout(), vk::ShaderStageFlagBits::eAll, 0, sizeof(DrawPushConstants), &pc);
			cmd.draw(m_size_gizmo_vertex_count, 1, 0, 0);
		}
	}

	if (m_imgui_ready) {
		ImGui::SetCurrentContext(m_imgui_context);
		ImDrawData* draw_data = ImGui::GetDrawData();
		if (draw_data != nullptr) {
			ImGui_ImplVulkan_RenderDrawData(draw_data, cmd);
		}
	}
}

void DebugPass::createResources(const renderer::VulkanCore& core) {
	ZoneScoped;
	const auto& device = core.getDevice();
	const auto& layouts = m_shader_layout.getDescriptorSetLayouts();
	if (layouts.empty()) {
		TOAST_CRITICAL("Render", "ShaderLayout has no descriptor set layouts");
		return;
	}

	const vk::DescriptorSetLayout frame_set_layout = *layouts[0];
	const vk::DescriptorPool pool = VulkanRenderer::instance->getDescriptorPoolHandle();

	m_frame_descriptor_sets.clear();
	m_frame_descriptor_sets.reserve(VulkanRenderer::k_frames_in_flight);

	for (uint32_t i = 0; i < VulkanRenderer::k_frames_in_flight; ++i) {
		const vk::DescriptorSetAllocateInfo alloc_info(pool, 1, &frame_set_layout);
		auto allocated = device.allocateDescriptorSets(alloc_info);
		m_frame_descriptor_sets.push_back(std::move(allocated[0]));
		setDebugName(core, *m_frame_descriptor_sets[i], std::format("DebugPass FrameSet[{}]", i));

		const auto* frame_res = VulkanRenderer::instance->getFrameUBORes(i);
		if (!frame_res->gpu_buffer.has_value()) {
			TOAST_CRITICAL("Render", "Frame UBO buffer missing for frame {}", i);
			continue;
		}

		const vk::DescriptorBufferInfo buffer_info(**frame_res->gpu_buffer, 0, sizeof(FrameUBO));
		const vk::WriteDescriptorSet write(
		    *m_frame_descriptor_sets[i], 0, 0, 1, vk::DescriptorType::eUniformBuffer, nullptr, &buffer_info
		);
		device.updateDescriptorSets(write, {});
	}

	m_line_vertex_buffers.resize(VulkanRenderer::k_frames_in_flight);
	m_line_vertex_counts.assign(VulkanRenderer::k_frames_in_flight, 0);
	m_fill_vertex_buffers.resize(VulkanRenderer::k_frames_in_flight);
	m_fill_vertex_counts.assign(VulkanRenderer::k_frames_in_flight, 0);

	createGizmoGeometry(core);

	createTranslateGizmoGeometry(core);
	createRotateGizmoGeometry(core);
	createScaleGizmoGeometry(core);
	createSizeGizmoGeometry(core);
}

void DebugPass::createBillboardResources(
    const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent
) {
	ZoneScoped;
	const auto shader = acquireShader("core://Mafia Voxels/shaders/debug_billboard.slang");
	if (!shader) {
		TOAST_ERROR("Render", "DebugPass billboard shader unavailable, debug billboards will not draw");
		return;
	}

	m_billboard_layout.rebuild(core, shader->reflection, "DebugPass Billboard");

	VulkanPipeline::Config config;
	config.pipeline_type = VulkanPipeline::PipelineType::graphics;
	config.debug_name = "DebugPass Billboard";
	config.color_format = color_format;
	config.depth_format = depth_format;
	config.extent = extent;
	config.shader_spirv = shader->spirv;
	config.pipeline_layout = *m_billboard_layout.getPipelineLayout();
	config.topology = vk::PrimitiveTopology::eTriangleList;
	config.cull_mode = vk::CullModeFlagBits::eNone;
	config.depth_test = true;
	config.depth_write = false;
	config.blend_preset = VulkanPipeline::BlendPreset::alpha;
	m_billboard_pipeline.rebuild(core, config);

	const auto& device = core.getDevice();

	const auto sampler_ci = linearClampMippedSamplerInfo(VK_LOD_CLAMP_NONE);
	m_billboard_sampler = vk::raii::Sampler(device, sampler_ci);
	setDebugName(core, *m_billboard_sampler, "DebugPass BillboardSampler");

	const auto& layouts = m_billboard_layout.getDescriptorSetLayouts();
	if (layouts.empty()) {
		TOAST_ERROR("Render", "DebugPass billboard layout has no descriptor sets");
		return;
	}

	const vk::DescriptorPool pool = VulkanRenderer::instance->getDescriptorPoolHandle();
	const vk::DescriptorSetLayout frame_set_layout = *layouts[0];

	m_billboard_frame_sets.clear();
	m_billboard_frame_sets.reserve(VulkanRenderer::k_frames_in_flight);
	for (uint32_t i = 0; i < VulkanRenderer::k_frames_in_flight; ++i) {
		const vk::DescriptorSetAllocateInfo alloc_info(pool, 1, &frame_set_layout);
		auto allocated = device.allocateDescriptorSets(alloc_info);
		m_billboard_frame_sets.push_back(std::move(allocated[0]));
		setDebugName(core, *m_billboard_frame_sets[i], std::format("DebugPass BillboardFrameSet[{}]", i));

		const auto* frame_res = VulkanRenderer::instance->getFrameUBORes(i);
		if (!frame_res->gpu_buffer.has_value()) {
			continue;
		}
		const vk::DescriptorBufferInfo buffer_info(**frame_res->gpu_buffer, 0, sizeof(FrameUBO));
		const vk::WriteDescriptorSet write(
		    *m_billboard_frame_sets[i], 0, 0, 1, vk::DescriptorType::eUniformBuffer, nullptr, &buffer_info
		);
		device.updateDescriptorSets(write, {});
	}
}

auto DebugPass::billboardTextureSet(const renderer::VulkanCore& core, vk::ImageView view) -> vk::DescriptorSet {
	if (const auto it = m_billboard_texture_sets.find(view); it != m_billboard_texture_sets.end()) {
		return *it->second;
	}

	const auto& layouts = m_billboard_layout.getDescriptorSetLayouts();
	if (layouts.size() < 2) {
		return nullptr;
	}

	const auto& device = core.getDevice();
	const vk::DescriptorSetLayout texture_set_layout = *layouts[1];
	const vk::DescriptorSetAllocateInfo alloc_info(VulkanRenderer::instance->getDescriptorPoolHandle(), 1, &texture_set_layout);
	auto allocated = device.allocateDescriptorSets(alloc_info);

	vk::DescriptorImageInfo image_info {};
	image_info.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
	image_info.imageView = view;
	image_info.sampler = *m_billboard_sampler;

	const vk::WriteDescriptorSet write(*allocated[0], 0, 0, 1, vk::DescriptorType::eCombinedImageSampler, &image_info);
	device.updateDescriptorSets(write, {});

	auto [it, _] = m_billboard_texture_sets.emplace(view, std::move(allocated[0]));
	return *it->second;
}

void DebugPass::initImGui(const renderer::VulkanCore& core, vk::Format color_format, vk::Format depth_format) {
	ZoneScoped;
	IMGUI_CHECKVERSION();
	ImGuiContext* previous = ImGui::GetCurrentContext();
	m_imgui_context = ImGui::CreateContext();
	ImGui::SetCurrentContext(m_imgui_context);
	ImGuiIO& io = ImGui::GetIO();
	io.BackendPlatformName = "toast_engine (manual input feed)";
	io.BackendRendererName = "imgui_impl_vulkan";
	if (toast::runMode() == toast::RunMode::packed) {
		io.IniFilename = nullptr;
	}

	// FIXME no OS cursor or clipboard integration yet
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
	io.SetClipboardTextFn = nullptr;
	io.GetClipboardTextFn = nullptr;

	const std::array<vk::Format, 1> color_formats {color_format};
	vk::PipelineRenderingCreateInfo rendering_ci {};
	rendering_ci.colorAttachmentCount = 1;
	rendering_ci.pColorAttachmentFormats = color_formats.data();
	// must match the depth attachment of the shared scope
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
		TOAST_ERROR("DebugPass", "Failed to initialize ImGui Vulkan backend");
		ImGui::DestroyContext(m_imgui_context);
	}
	ImGui::SetCurrentContext(previous);
}

void DebugPass::createGizmoGeometry(const renderer::VulkanCore& core) {
	ZoneScoped;
	constexpr float k_shaft_length = 0.8f;
	constexpr float k_shaft_half_size = 0.02f;
	constexpr float k_head_length = 0.25f;
	constexpr float k_head_half_size = 0.06f;

	const glm::vec4 k_red {1.0f, 0.1f, 0.1f, 1.0f};
	const glm::vec4 k_green {0.1f, 1.0f, 0.1f, 1.0f};
	const glm::vec4 k_blue {0.1f, 0.1f, 1.0f, 1.0f};

	std::vector<debug::Vertex> vertices;

	for (const auto& [axis, color] : {
	       std::pair {0,   k_red},
          std::pair {1, k_green},
          std::pair {2,  k_blue}
	}) {
		appendShaftAlongAxis(vertices, axis, k_shaft_length, k_shaft_half_size, color);
		appendPyramidAlongAxis(vertices, axis, k_shaft_length, k_shaft_length + k_head_length, k_head_half_size, color);
	}

	m_gizmo_vertex_count = static_cast<uint32_t>(vertices.size());

	vk::BufferCreateInfo buffer_ci {};
	buffer_ci.size = vertices.size() * sizeof(debug::Vertex);
	buffer_ci.usage = vk::BufferUsageFlagBits::eVertexBuffer;

	vma::AllocationCreateInfo alloc_ci {};
	alloc_ci.usage = vma::MemoryUsage::eAuto;
	alloc_ci.flags = vma::AllocationCreateFlagBits::eMapped | vma::AllocationCreateFlagBits::eHostAccessSequentialWrite;

	m_gizmo_vertex_buffer = core.getAllocator().createBuffer(buffer_ci, alloc_ci);
	setDebugName(core, *m_gizmo_vertex_buffer, "DebugPass GizmoVertexBuffer");

	void* mapped = m_gizmo_vertex_buffer.getAllocation().getInfo().pMappedData;
	std::memcpy(mapped, vertices.data(), vertices.size() * sizeof(debug::Vertex));
	m_gizmo_vertex_buffer.getAllocation().flush(0, vertices.size() * sizeof(debug::Vertex));
}

void DebugPass::createTranslateGizmoGeometry(const renderer::VulkanCore& core) {
	using namespace gizmo_layout;

	const glm::vec4 k_white {1.0f, 1.0f, 1.0f, 1.0f};

	std::vector<debug::Vertex> vertices;

	auto record_handle = [&](GizmoHandle handle, size_t start, glm::vec4 base_color) {
		m_translate_gizmo_handles[static_cast<size_t>(handle)] = {
		  static_cast<uint32_t>(start), static_cast<uint32_t>(vertices.size() - start), base_color
		};
	};

	for (int axis = 0; axis < 3; ++axis) {
		const size_t start = vertices.size();
		appendShaftAlongAxis(vertices, axis, k_shaft_length, k_shaft_half_size, k_white);
		appendPyramidAlongAxis(vertices, axis, k_shaft_length, k_shaft_length + k_head_length, k_head_half_size, k_white);
		record_handle(k_axis_handles[axis], start, k_axis_colors[axis]);
	}

	constexpr std::array<GizmoHandle, 3> plane_handles {GizmoHandle::plane_xy, GizmoHandle::plane_yz, GizmoHandle::plane_xz};
	constexpr std::array<int, 3> plane_normal_axis {2, 0, 1};    // xy Z yz X xz Y
	const std::array<glm::vec4, 3> plane_colors {
	  glm::vec4 {0.161f, 0.678f,   1.0f, 1.0f},
     glm::vec4 {  1.0f, 0.086f, 0.349f, 1.0f},
     glm::vec4 {  0.0f,   1.0f, 0.251f, 1.0f}
	};
	for (int i = 0; i < 3; ++i) {
		const size_t start = vertices.size();
		appendQuad(vertices, plane_normal_axis[i], k_plane_offset, k_plane_size, k_white);
		record_handle(plane_handles[i], start, plane_colors[i]);
	}

	{
		const size_t start = vertices.size();
		appendBox(vertices, glm::vec3(-k_center_half_size), glm::vec3(k_center_half_size), k_white);
		record_handle(GizmoHandle::center, start, glm::vec4(0.9f, 0.9f, 0.9f, 1.0f));
	}

	vk::BufferCreateInfo buffer_ci {};
	buffer_ci.size = vertices.size() * sizeof(debug::Vertex);
	buffer_ci.usage = vk::BufferUsageFlagBits::eVertexBuffer;

	vma::AllocationCreateInfo alloc_ci {};
	alloc_ci.usage = vma::MemoryUsage::eAuto;
	alloc_ci.flags = vma::AllocationCreateFlagBits::eMapped | vma::AllocationCreateFlagBits::eHostAccessSequentialWrite;

	m_translate_gizmo_vertex_buffer = core.getAllocator().createBuffer(buffer_ci, alloc_ci);
	setDebugName(core, *m_translate_gizmo_vertex_buffer, "DebugPass TranslateGizmoVertexBuffer");

	void* mapped = m_translate_gizmo_vertex_buffer.getAllocation().getInfo().pMappedData;
	std::memcpy(mapped, vertices.data(), vertices.size() * sizeof(debug::Vertex));
	m_translate_gizmo_vertex_buffer.getAllocation().flush(0, vertices.size() * sizeof(debug::Vertex));
}

void DebugPass::createRotateGizmoGeometry(const renderer::VulkanCore& core) {
	using namespace gizmo_layout;
	const glm::vec4 k_white {1.0f, 1.0f, 1.0f, 1.0f};

	std::vector<debug::Vertex> vertices;

	for (int axis = 0; axis < 3; ++axis) {
		const size_t start = vertices.size();
		appendRing(vertices, axis, k_ring_radius, k_ring_thickness, k_ring_segments, k_white);
		m_rotate_gizmo_handles[static_cast<size_t>(k_axis_handles[axis])] = {
		  static_cast<uint32_t>(start), static_cast<uint32_t>(vertices.size() - start), k_axis_colors[axis]
		};
	}

	vk::BufferCreateInfo buffer_ci {};
	buffer_ci.size = vertices.size() * sizeof(debug::Vertex);
	buffer_ci.usage = vk::BufferUsageFlagBits::eVertexBuffer;

	vma::AllocationCreateInfo alloc_ci {};
	alloc_ci.usage = vma::MemoryUsage::eAuto;
	alloc_ci.flags = vma::AllocationCreateFlagBits::eMapped | vma::AllocationCreateFlagBits::eHostAccessSequentialWrite;

	m_rotate_gizmo_vertex_buffer = core.getAllocator().createBuffer(buffer_ci, alloc_ci);
	setDebugName(core, *m_rotate_gizmo_vertex_buffer, "DebugPass RotateGizmoVertexBuffer");

	void* mapped = m_rotate_gizmo_vertex_buffer.getAllocation().getInfo().pMappedData;
	std::memcpy(mapped, vertices.data(), vertices.size() * sizeof(debug::Vertex));
	m_rotate_gizmo_vertex_buffer.getAllocation().flush(0, vertices.size() * sizeof(debug::Vertex));
}

void DebugPass::createScaleGizmoGeometry(const renderer::VulkanCore& core) {
	using namespace gizmo_layout;
	const glm::vec4 k_white {1.0f, 1.0f, 1.0f, 1.0f};

	std::vector<debug::Vertex> vertices;

	for (int axis = 0; axis < 3; ++axis) {
		const size_t start = vertices.size();
		appendShaftAlongAxis(vertices, axis, k_shaft_length, k_shaft_half_size, k_white);

		glm::vec3 min(-k_scale_head_half_size);
		glm::vec3 max(k_scale_head_half_size);
		min[axis] = k_shaft_length;
		max[axis] = k_shaft_length + (2.0f * k_scale_head_half_size);
		appendBox(vertices, min, max, k_white);

		m_scale_gizmo_handles[static_cast<size_t>(k_axis_handles[axis])] = {
		  static_cast<uint32_t>(start), static_cast<uint32_t>(vertices.size() - start), k_axis_colors[axis]
		};
	}

	{
		const size_t start = vertices.size();
		appendBox(vertices, glm::vec3(-k_center_half_size), glm::vec3(k_center_half_size), k_white);
		m_scale_gizmo_handles[static_cast<size_t>(GizmoHandle::center)] = {
		  static_cast<uint32_t>(start), static_cast<uint32_t>(vertices.size() - start), glm::vec4(0.9f, 0.9f, 0.9f, 1.0f)
		};
	}

	vk::BufferCreateInfo buffer_ci {};
	buffer_ci.size = vertices.size() * sizeof(debug::Vertex);
	buffer_ci.usage = vk::BufferUsageFlagBits::eVertexBuffer;

	vma::AllocationCreateInfo alloc_ci {};
	alloc_ci.usage = vma::MemoryUsage::eAuto;
	alloc_ci.flags = vma::AllocationCreateFlagBits::eMapped | vma::AllocationCreateFlagBits::eHostAccessSequentialWrite;

	m_scale_gizmo_vertex_buffer = core.getAllocator().createBuffer(buffer_ci, alloc_ci);
	setDebugName(core, *m_scale_gizmo_vertex_buffer, "DebugPass ScaleGizmoVertexBuffer");

	void* mapped = m_scale_gizmo_vertex_buffer.getAllocation().getInfo().pMappedData;
	std::memcpy(mapped, vertices.data(), vertices.size() * sizeof(debug::Vertex));
	m_scale_gizmo_vertex_buffer.getAllocation().flush(0, vertices.size() * sizeof(debug::Vertex));
}

void DebugPass::createSizeGizmoGeometry(const renderer::VulkanCore& core) {
	using namespace gizmo_layout;
	const glm::vec4 k_white {1.0f, 1.0f, 1.0f, 1.0f};

	std::vector<debug::Vertex> vertices;
	appendSphere(vertices, k_size_dot_half_size * 1.25f, 8, 12, k_white);
	m_size_gizmo_vertex_count = static_cast<uint32_t>(vertices.size());

	vk::BufferCreateInfo buffer_ci {};
	buffer_ci.size = vertices.size() * sizeof(debug::Vertex);
	buffer_ci.usage = vk::BufferUsageFlagBits::eVertexBuffer;

	vma::AllocationCreateInfo alloc_ci {};
	alloc_ci.usage = vma::MemoryUsage::eAuto;
	alloc_ci.flags = vma::AllocationCreateFlagBits::eMapped | vma::AllocationCreateFlagBits::eHostAccessSequentialWrite;

	m_size_gizmo_vertex_buffer = core.getAllocator().createBuffer(buffer_ci, alloc_ci);
	setDebugName(core, *m_size_gizmo_vertex_buffer, "DebugPass SizeGizmoVertexBuffer");

	void* mapped = m_size_gizmo_vertex_buffer.getAllocation().getInfo().pMappedData;
	std::memcpy(mapped, vertices.data(), vertices.size() * sizeof(debug::Vertex));
	m_size_gizmo_vertex_buffer.getAllocation().flush(0, vertices.size() * sizeof(debug::Vertex));
}

void DebugPass::ensureLineCapacity(const renderer::VulkanCore& core, DynamicVertexBuffer& buffer, size_t required_vertex_count) {
	const vk::DeviceSize required_bytes = required_vertex_count * sizeof(debug::Vertex);
	if (required_bytes <= buffer.capacity_bytes) {
		return;
	}

	const vk::DeviceSize new_capacity = std::max<vk::DeviceSize>(required_bytes * 2, sizeof(debug::Vertex) * 1024);

	vk::BufferCreateInfo buffer_ci {};
	buffer_ci.size = new_capacity;
	buffer_ci.usage = vk::BufferUsageFlagBits::eVertexBuffer;

	vma::AllocationCreateInfo alloc_ci {};
	alloc_ci.usage = vma::MemoryUsage::eAuto;
	alloc_ci.flags = vma::AllocationCreateFlagBits::eMapped | vma::AllocationCreateFlagBits::eHostAccessSequentialWrite;

	buffer.buffer = core.getAllocator().createBuffer(buffer_ci, alloc_ci);
	buffer.capacity_bytes = new_capacity;
	buffer.mapped = buffer.buffer.getAllocation().getInfo().pMappedData;
	setDebugName(core, *buffer.buffer, "DebugPass LineVertexBuffer");
}

}

#endif
