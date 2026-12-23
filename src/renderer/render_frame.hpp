/**
 * @file render_frame.hpp
 * @author Xein
 * @date 08 Dec 2026
 */

#pragma once

#include "renderer/debug/debug_draw.hpp"
#include "renderer/fwd.hpp"
#include "renderer/gpu_types.hpp"
#include "renderer/settings/post_process_settings.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <toast/assets/core_types.hpp>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace assets {
class Material;
}

namespace renderer {

class VulkanMesh;
class VoxelGpuStorage;

struct ShadowView {
	glm::mat4 view_projection {1.0f};

	glm::vec4 cull_sphere {0.0f};

	uint32_t layer = 0;
	uint32_t resolution = 0;
	bool directional = false;
};

struct ShadowFrame {
	std::vector<ShadowView> views;

	std::vector<glm::mat4> matrices;
};

struct MeshInstanceProxy {
	VulkanMesh* mesh = nullptr;
	Material* material = nullptr;
	Material* root_material = nullptr;
	uint64_t node_rid = 0;
	glm::mat4 model = glm::mat4(1.0f);

	glm::vec3 bounds_center {0.0f};
	float bounds_radius = 0.0f;

	// joint_count > 0 selects the skinned pipeline
	uint32_t joint_offset = 0;
	uint32_t joint_count = 0;

	uint32_t instance_index = 0;

	static constexpr uint32_t k_no_posed_vertices = ~0u;

	uint32_t posed_vertex_offset = k_no_posed_vertices;

	bool visible = true;

	bool outlined = false;
};

struct VoxelVolumeProxy {
	glm::mat4 model {1.0f};
	glm::mat4 inverse_model {1.0f};
	glm::mat4 previous_model {1.0f};

	glm::vec4 highlight {0.0f};

	uint64_t node_rid = 0;

	glm::uvec3 brick_dims {0};
	uint32_t record_index = 0;

	glm::vec3 bounds_center {0.0f};
	float bounds_radius = 0.0f;

	float view_distance = 0.0f;

	bool has_previous = false;

	bool camera_inside = false;

	bool mirrored = false;

	bool visible = true;

	bool outlined = false;
};

struct UIWorldPanelProxy {
	vk::ImageView view = nullptr;
	glm::mat4 model = glm::mat4(1.0f);
	bool always_on_top = false;
};

enum class GizmoTool : uint8_t {
	select,
	translate,
	rotate,
	scale,
	ruler,
	volume_faces,
};

enum class GizmoHandle : int8_t {
	none = -1,
	axis_x = 0,
	axis_y = 1,
	axis_z = 2,
	plane_xy = 3,
	plane_yz = 4,
	plane_xz = 5,
	center = 6,

	size_neg_x = 7,
	size_pos_x = 8,
	size_neg_y = 9,
	size_pos_y = 10,
	size_neg_z = 11,
	size_pos_z = 12,
};

namespace gizmo_layout {

[[nodiscard]]
constexpr auto isSizeHandle(GizmoHandle handle) noexcept -> bool {
	return handle >= GizmoHandle::size_neg_x && handle <= GizmoHandle::size_pos_z;
}

[[nodiscard]]
constexpr auto sizeHandleAxis(GizmoHandle handle) noexcept -> int {
	return (static_cast<int>(handle) - static_cast<int>(GizmoHandle::size_neg_x)) / 2;
}

[[nodiscard]]
constexpr auto sizeHandleSign(GizmoHandle handle) noexcept -> float {
	return (static_cast<int>(handle) - static_cast<int>(GizmoHandle::size_neg_x)) % 2 == 0 ? -1.0f : 1.0f;
}

constexpr float k_screen_size = 0.15f;

constexpr float k_shaft_length = 0.8f;
constexpr float k_shaft_half_size = 0.02f;
constexpr float k_head_length = 0.25f;
constexpr float k_head_half_size = 0.06f;

constexpr float k_plane_offset = 0.25f;
constexpr float k_plane_size = 0.2f;
constexpr float k_center_half_size = 0.06f;

constexpr float k_axis_hit_radius = 0.05f;
constexpr float k_center_hit_radius = 0.12f;

constexpr float k_ring_radius = 0.9f;
constexpr float k_ring_thickness = 0.05f;
constexpr int k_ring_segments = 48;

constexpr float k_scale_head_half_size = 0.07f;

constexpr float k_size_dot_half_size = 0.05f;
constexpr float k_size_dot_hit_radius = 0.09f;
constexpr float k_min_collider_extent = 0.01f;

inline auto ringBasis(const glm::vec3& axis) -> std::pair<glm::vec3, glm::vec3> {
	const glm::vec3 reference = std::abs(glm::dot(axis, glm::vec3(0, 0, 1))) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
	const glm::vec3 u = glm::normalize(glm::cross(axis, reference));
	const glm::vec3 v = glm::cross(axis, u);
	return {u, v};
}

}

struct SizeHandleDraw {
	glm::vec3 world_position {0.0f};
	GizmoHandle handle = GizmoHandle::none;
};

constexpr size_t k_max_size_handles = 6;

struct TransformGizmoDraw {
	bool visible = false;
	GizmoTool tool = GizmoTool::select;
	GizmoHandle hover = GizmoHandle::none;
	GizmoHandle active = GizmoHandle::none;
	glm::mat4 model {1.0f};

	float drag_scale_factor = 1.0f;

	std::array<SizeHandleDraw, k_max_size_handles> size_handles {};
	uint32_t size_handle_count = 0;
	float size_handle_scale = 1.0f;
};

struct GizmoState {
	glm::vec3 origin {0.0f};
	glm::quat orientation {1.0f, 0.0f, 0.0f, 0.0f};
	float drag_scale_factor = 1.0f;

	std::array<SizeHandleDraw, k_max_size_handles> size_handles {};
	uint32_t size_handle_count = 0;
	float size_handle_scale = 1.0f;

	bool visible = false;
	GizmoTool tool = GizmoTool::select;
	GizmoHandle hover = GizmoHandle::none;
	GizmoHandle active = GizmoHandle::none;
};

#if defined(TOAST_DEV_TOOLS)
struct ImGuiKeyEvent {
	int32_t key = 0;
	bool down = false;
};

struct ImGuiInputSnapshot {
	glm::vec2 mouse_pos {-1.0f, -1.0f};    // -1 -1 when outside the window
	std::array<bool, 3> mouse_down {};     // 0 left 1 right 2 middle
	float mouse_wheel_x = 0.0f;
	float mouse_wheel_y = 0.0f;
	std::vector<ImGuiKeyEvent> key_events;
	std::vector<uint32_t> char_events;
};
#endif

struct LightStats {
	uint32_t submitted = 0;
	uint32_t offscreen = 0;
	uint32_t truncated = 0;
	uint32_t spot_shadows = 0;
	uint32_t point_shadows = 0;
	uint32_t spot_denied = 0;
	uint32_t point_denied = 0;
	uint64_t shadow_displaced = 0;
};

struct RenderFrame {
	FrameUBO frame_data;

	std::vector<MeshInstanceProxy> mesh_instances;

	std::vector<VoxelVolumeProxy> voxel_instances;
	std::vector<VoxelVolumeProxy> voxel_outline_only;

	std::shared_ptr<const VoxelGpuStorage> voxel_storage;

	std::vector<assets::HandleBase> asset_refs;

	std::vector<GpuLight> lights;

	ShadowFrame shadows;

	std::vector<glm::mat4> joint_matrices;

	std::vector<InstanceData> instance_data;

	std::vector<InstanceData> shadow_instance_data;

	struct MaterialRange {
		Material* root_material = nullptr;
		uint32_t begin = 0;
		uint32_t end = 0;
	};

	std::vector<MaterialRange> material_ranges;

	std::vector<FogVolumeGpu> fog_volumes;

	std::vector<debug::Vertex> debug_line_vertices;    // pairs form line segments
	std::vector<debug::Vertex> debug_triangle_vertices;
	std::vector<glm::mat4> debug_gizmo_instances;
	std::vector<debug::Billboard> debug_billboards;
	std::vector<debug::Mesh> debug_meshes;

	std::vector<vk::CommandBuffer> ui_command_buffers;
	std::vector<vk::ImageView> ui_output_views;
	std::vector<UIWorldPanelProxy> ui_world_panels;
	std::shared_ptr<const void> ui_slot_guard;

#if defined(TOAST_DEV_TOOLS)
	ImGuiInputSnapshot imgui_input;
#endif

	PostProcessSettings post_process;

	uint64_t sequence = 0;

	LightStats light_stats;

	TransformGizmoDraw transform_gizmo;

	glm::vec2 viewport_extent {0.0f};
	glm::vec2 output_extent {0.0f};
	glm::vec2 jitter_ndc {0.0f};

	float near_plane = 0.0f;

	float camera_near = 0.01f;
	float camera_far = 5000.0f;

	float cluster_near = 0.1f;
	float cluster_far = 5000.0f;

	uint32_t render_mode = 0;

	int32_t probe_capture_index = -1;
	uint32_t probe_capture_face = 0;

	int32_t irradiance_capture_index = -1;
	uint32_t irradiance_capture_face = 0;

	uint32_t capture_extent = 0;

	bool taa_active = false;

	bool taa_reset = false;
};

}
