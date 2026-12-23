/**
 * @file editor_viewport.cpp
 * @author Xein
 * @date 15 Dec 2026
 */

#include "renderer/editor_viewport.hpp"

#include "renderer/editor_render_events.hpp"
#include "renderer/gpu.hpp"
#include "renderer/nodes/camera.hpp"
#include "renderer/output/shared_texture_output_target.hpp"
#include "renderer/passes.hpp"
#include "renderer/passes/debug/gizmo_draw_exchange.hpp"
#include "renderer/vulkan_renderer.hpp"

namespace renderer {

namespace {

auto rendererOrNull() -> VulkanRenderer* {
	return VulkanRenderer::instance;
}

auto targetOrNull() -> SharedTextureOutputTarget* {
	auto* r = rendererOrNull();
	return r != nullptr ? dynamic_cast<SharedTextureOutputTarget*>(&const_cast<IOutputTarget&>(r->getOutputTarget())) : nullptr;
}

}

EditorViewport::EditorViewport(std::shared_ptr<GizmoDrawExchange> gizmo)
    : m_override(std::make_unique<Camera>()),
      m_gizmo(std::move(gizmo)) {
	m_passes.subscribe<event::RequestRenderPasses>([](const event::RequestRenderPasses& /*e*/) {
		event::RenderPassList list;
		for (const PassInfo& pass : listPasses()) {
			list.passes.push_back({.name = pass.name, .enabled = pass.enabled});
		}
		event::send<event::RenderPassList>(list);
		return true;
	});
	m_passes.subscribe<event::SetRenderPassEnabled>([](const event::SetRenderPassEnabled& e) {
		setPassEnabled(e.name, e.enabled);
		return true;
	});
}

EditorViewport::~EditorViewport() {
	if (auto* r = rendererOrNull()) {
		r->forgetCamera(m_override.get());
	}
}

void EditorViewport::setOwner(const toast::INodeOwner* owner) {
	if (auto* r = rendererOrNull()) {
		r->setRenderOwnerFilter(owner);
	}
}

void EditorViewport::setSecondaryOwner(const toast::INodeOwner* owner, const glm::mat4& transform, const toast::Node* hidden) {
	if (auto* r = rendererOrNull()) {
		r->setSecondaryOwner(owner, transform, hidden);
	}
}

auto EditorViewport::secondaryOwner() const -> const toast::INodeOwner* {
	const auto* r = rendererOrNull();
	return r != nullptr ? r->secondaryOwner() : nullptr;
}

void EditorViewport::setOutlined(std::vector<u64> rids) {
	if (auto* r = rendererOrNull()) {
		r->setOutlinedNodes(std::move(rids));
	}
}

void EditorViewport::setGameView(bool game_view) {
	if (auto* r = rendererOrNull()) {
		r->setGameView(game_view);
	}
}

void EditorViewport::setDebugDrawEnabled(bool enabled) {
	if (auto* r = rendererOrNull()) {
		r->setDebugDrawEnabled(enabled);
	}
}

void EditorViewport::setCameraOverride(const editor::CameraView* camera) {
	auto* r = rendererOrNull();
	if (r == nullptr) {
		return;
	}
	if (camera == nullptr) {
		r->setCameraOverride(nullptr);
		return;
	}
	m_override->orthographic = camera->projection == editor::Projection::orthographic;
	m_override->ortho_height = camera->ortho_height;
	m_override->fov = camera->fov;
	m_override->near_plane = camera->near_plane;
	m_override->far_plane = camera->far_plane;
	m_override->world_position = camera->position;
	m_override->world_rotation = camera->rotation;
	m_override->syncTransform();
	r->setCameraOverride(m_override.get());
}

auto EditorViewport::activeCamera() const -> std::optional<editor::CameraView> {
	const auto* r = rendererOrNull();
	const Camera* camera = r != nullptr ? r->activeCamera() : nullptr;
	if (camera == nullptr) {
		return std::nullopt;
	}
	camera->syncTransform();
	return editor::CameraView {
	  .position = camera->world_position,
	  .rotation = camera->world_rotation,
	  .projection = camera->orthographic ? editor::Projection::orthographic : editor::Projection::perspective,
	  .fov = camera->fov,
	  .ortho_height = camera->ortho_height,
	  .near_plane = camera->near_plane,
	  .far_plane = camera->far_plane,
	};
}

auto EditorViewport::size() const -> glm::vec2 {
	const IGpu* gpu = renderer::gpu();
	if (gpu == nullptr) {
		return {0.0F, 0.0F};
	}
	const auto extent = gpu->outputExtent();
	return {static_cast<float>(extent.width), static_cast<float>(extent.height)};
}

auto EditorViewport::getFrame(void* dst, u32 dst_capacity, editor::ViewportFrame* out) -> int {
	auto* target = targetOrNull();
	if (target == nullptr) {
		return 0;
	}
	ViewportFrameDesc desc {};
	const int result = target->copyLatestFrame(dst, dst_capacity, &desc);
	if (out != nullptr) {
		*out = {.width = desc.width, .height = desc.height, .row_pitch = desc.row_pitch, .frame_id = desc.frame_id};
	}
	return result;
}

void EditorViewport::requestReadback() {
	if (auto* target = targetOrNull()) {
		target->requestReadback();
	}
}

void EditorViewport::resize(u32 width, u32 height) {
	if (auto* r = rendererOrNull(); r != nullptr && targetOrNull() != nullptr) {
		r->applyResize({width, height});
	}
}

auto EditorViewport::enableShared(u64 adapter_luid, const u8* adapter_uuid) -> bool {
	auto* target = targetOrNull();
	return target != nullptr && target->enableSharedTextures(adapter_luid, adapter_uuid);
}

void EditorViewport::disableShared() {
	if (auto* target = targetOrNull()) {
		target->disableSharedTextures();
	}
}

auto EditorViewport::getSharedFrame(editor::ViewportSharedFrame* out) -> int {
	auto* target = targetOrNull();
	if (target == nullptr) {
		return -1;
	}
	ViewportSharedFrameDesc desc {};
	const int result = target->sharedFrame(&desc);
	if (out != nullptr && result == 1) {
		*out = {
		  .width = desc.width,
		  .height = desc.height,
		  .frame_id = desc.frame_id,
		  .generation = desc.generation,
		  .memory_size = desc.memory_size,
		  .slot = desc.slot,
		  .slot_count = desc.slot_count,
		};
	}
	return result;
}

auto EditorViewport::exportSharedSlot(u64 generation, u32 slot, editor::ViewportSharedHandles* out) -> bool {
	auto* target = targetOrNull();
	ViewportSharedHandles handles {};
	if (target == nullptr || out == nullptr || !target->exportSharedSlot(generation, slot, &handles)) {
		return false;
	}
	*out = {.image = handles.image, .ready = handles.ready, .done = handles.done};
	return true;
}

auto EditorViewport::holdSharedSlot(u64 generation, u32 slot, u64 frame_id) -> bool {
	auto* target = targetOrNull();
	return target != nullptr && target->holdSharedSlot(generation, slot, frame_id);
}

void EditorViewport::releaseSharedSlot(u64 generation, u32 slot, bool consumed) {
	if (auto* target = targetOrNull()) {
		target->releaseSharedSlot(generation, slot, consumed);
	}
}

// a host that embeds the viewport has no window events of its own so it says when it is in the background
void EditorViewport::setWindowState(bool focused, bool minimized) {
	if (auto* r = rendererOrNull()) {
		r->setApplicationFocused(focused);
		r->setRenderingPaused(minimized);
	}
}

// ids are the render modes the passes read from the frame
auto EditorViewport::debugViews() const -> std::vector<editor::DebugView> {
	return {
	  { 0,             "Lit",   "Scene",                                                   ""                                              },
	  { 1,         "Cluster Heatmap",   "Scene",                    "Forward+ debug view: per-pixel clustered light count (blue=0, red=8+)"},
	  { 2,                  "Albedo", "Surface",                                              "Base colour as sampled, before any lighting"},
	  { 3,                  "Normal", "Surface",                                             "World-space shading normal, remapped to 0..1"},
	  { 4,    "Metallic / Roughness", "Surface",                                                      "Red is metallic, green is roughness"},
	  { 5,                 "Ambient", "Surface",                                     "Ambient radiance reaching the surface, before albedo"},
	  { 6,
		 "Specular IBL", "Surface",
		 "Prefiltered environment along the reflection vector - the only thing lighting a metal in an unlit scene"                           },
	  { 7,
		 "Specular IBL (mip 0)", "Surface",
		 "Same lookup pinned to the sharpest mip - isolates whether the coarse mips are the problem"                                         },
	  { 8,
		 "Reflection Vector", "Surface",
		 "Reflection direction remapped to 0..1 - shows which patch of the cubemap a surface samples"                                        },
	  { 9,
		 "Reflection Probes", "Surface",
		 "Which probe owns each surface (hue) and how strongly (brightness); grey means the global environment"                              },
	  {10,
		 "Probe Capture", "Surface",
		 "What the owning probe captured; magenta = no probe, yellow = unbaked, black = the capture itself is black"                         },
	  {11,
		 "Probe Cubemap", "Surface",
		 "The probe's cubemap along the view ray - look around inside the capture; roughness picks the mip"                                  },
	  {12,
		 "Normal Buffer", "Buffers",
		 "The G-buffer's world normals, read back out of the buffer SSR traces against; black means nothing wrote there"                     },
	  {13,        "Roughness Buffer", "Buffers",     "The other half of the G-buffer - what SSR uses to decide how much a surface reflects"},
	  {14,
		 "SSR Only", "Buffers",
		 "The traced reflection before it is weighted into the scene - separates a failed march from a discarded one"                        },
	  {15,
		 "Ambient Occlusion", "Buffers",
		 "The AO factor on its own - white is unoccluded, so a fully white image means the radius is too small for the scene's scale"        },
	  {16,
		 "Irradiance Volumes", "Buffers",
		 "Interpolated volume irradiance; magenta = no volume covers this point, yellow = covered but never baked"                           },
	  {17,
		 "Traced Shadows (visibility)", "Shadows",
		 "Ray-traced directional visibility on its own - white lit, black occluded. Needs ray query support"                                 },
	  {18,
		 "Traced Shadows (applied)", "Shadows",
		 "The lit scene multiplied by traced visibility, for comparing against the shadow-map result"                                        },
	  {19,
		 "Shadow Term", "Shadows",
		 "The shadow factor every light resolved to, strongest occlusion wins - white lit, black fully shadowed. Toggle 'Traced "
		 "shadows (all lights)' in the Toast Debug panel to swap a ray-traced reference under the same camera; wherever the two "
		 "disagree is the shadow map's error"                                                                                                },
	  {20,
		 "Voxel DDA Steps",	"Voxels",
		 "March cost per pixel in power-of-two bands, blue 1-3 steps up to magenta 256+, white where a ray hit the step cap. Hatched "
		 "pixels are box pixels whose ray missed but still marched. Meshes go grey; the legend and the voxel under the cursor show "
		 "bottom left"                                                                                                                       },
	  {21,
		 "Voxel Traversal Levels",	"Voxels",
		 "Where each ray spent its steps - blue skipping empty 32-voxel coarse cells, green skipping empty bricks, red stepping "
		 "voxel by voxel. Red far from any surface means empty-space skipping is not engaging"                                               },
	  {22,
		 "Voxel Brick Storage",	"Voxels",
		 "Each brick's storage - blue uniform (no pool memory), green shared with the asset, orange owned by this instance after a "
		 "write. Dark lines are brick edges, white coarse cells. Watch damaged bricks turn orange"                                           },
	  {23,
		 "Voxel Volumes",	"Voxels",
		 "One hue per volume, with the box footprint hatched where the ray missed - the rasterized area paid for but empty"                  },
	  {24,
		 "Voxel Materials",	"Voxels",
		 "One hue per physical material id. Magenta stripes are material 0, the default that every palette entry authored without a "
		 "material silently falls back to"                                                                                                   },
	  {25,        "Voxel Palette ID",  "Voxels",                                                                                         ""},
	  {26,
		 "Motion Vectors",	"Motion",
		 "Hue is direction and brightness is pixels moved. Grey pixels reproject from depth, magenta ones are reactive"                      },
	};
}

void EditorViewport::setDebugView(u32 id) {
	if (auto* r = rendererOrNull()) {
		r->setRenderMode(id);
	}
}

auto EditorViewport::supportsGizmoPass() const -> bool {
	return m_gizmo != nullptr && m_gizmo->ready();
}

void EditorViewport::setGizmoDrawList(const editor::GizmoDrawList* list) {
	if (m_gizmo) {
		m_gizmo->publish(list);
	}
}

}
