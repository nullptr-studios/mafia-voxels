#include "renderer/vulkan_renderer.hpp"

#include "renderer/assets/animation.hpp"
#include "renderer/assets/material.hpp"
#include "renderer/debug/editor_overlays.hpp"
#include "renderer/debug/voxel_debug.hpp"
#include "renderer/lighting/clustered_lighting_constants.hpp"
#include "renderer/lighting/cube_face_basis.hpp"
#include "renderer/lighting/frustum.hpp"
#include "renderer/lighting/light_culling.hpp"
#include "renderer/lighting/shadow_slots.hpp"
#include "renderer/nodes/animation_player.hpp"
#include "renderer/nodes/camera.hpp"
#include "renderer/nodes/directional_light.hpp"
#include "renderer/nodes/fog_volume.hpp"
#include "renderer/nodes/irradiance_volume.hpp"
#include "renderer/nodes/light.hpp"
#include "renderer/nodes/light_gizmo.hpp"
#include "renderer/nodes/mesh_node.hpp"
#include "renderer/nodes/point_light.hpp"
#include "renderer/nodes/post_process_volume.hpp"
#include "renderer/nodes/reflection_probe.hpp"
#include "renderer/nodes/spotlight.hpp"
#include "renderer/pass_flush.hpp"
#include "renderer/passes/debug/selection_outline.hpp"
#include "renderer/passes/geometry/depth_prepass.hpp"
#include "renderer/passes/geometry/material_pass.hpp"
#include "renderer/passes/geometry/skinning_pass.hpp"
#include "renderer/passes/geometry/voxel_pass.hpp"
#include "renderer/passes/lighting/environment_pass.hpp"
#include "renderer/passes/lighting/reflection_probe_pass.hpp"
#include "renderer/passes/lighting/shadow_pass.hpp"
#include "renderer/passes/lighting/traced_specular_pass.hpp"
#include "renderer/passes/post/taa_pass.hpp"
#include "renderer/raytracing/ray_tracing_scene.hpp"
#include "renderer/raytracing/skinned_blas_pool.hpp"
#include "renderer/render_events.hpp"
#include "renderer/resources/blue_noise.hpp"
#include "renderer/resources/video_textures.hpp"
#include "renderer/settings/renderer_settings.hpp"
#include "renderer/shaders/shader_compiler.hpp"
#include "renderer/vulkan_renderer_detail.hpp"

#include <iostream>
#include <iterator>
#include <toast/assets/assets.hpp>
#include <toast/profiler_phases.hpp>
#include <toast/settings/registry.hpp>
#include <toast/window/window_events.hpp>
#include <voxel/nodes/voxel_node.hpp>
#include <voxel/runtime_pool.hpp>
#include <voxel/volume_bounds.hpp>
#include <voxel/voxel_constants.hpp>

#if defined(_WIN32) && defined(TOAST_DEV_TOOLS)
#include <nsight/NGFX_GPUTrace_Vulkan.h>
#include <nsight/NGFX_GraphicsCapture_Vulkan.h>
#endif

#ifdef MemoryBarrier
#undef MemoryBarrier
#endif

namespace renderer {

namespace {
constexpr i32 k_key_f4 = (1 << 30) | 61;
}

VulkanRenderer* VulkanRenderer::instance = nullptr;

auto VulkanRenderer::getPrepassDrawnCount() const noexcept -> uint32_t {
	return m_depth_prepass != nullptr ? m_depth_prepass->getDrawnCount() : 0u;
}

auto VulkanRenderer::getPosedVertexBuffer(uint32_t frame_index) const -> vk::Buffer {
	return m_skinning_pass != nullptr ? m_skinning_pass->getPosedVertexBuffer(frame_index) : vk::Buffer {};
}

auto VulkanRenderer::materialUsesCutout(Material* material) const -> bool {
	if (material == nullptr) {
		return false;
	}

	// no lock since only the render thread mutates m_material_passes
	const auto it = m_material_passes.find(material);
	return it != m_material_passes.end() && it->second->usesCutout();
}

auto VulkanRenderer::getFailsafeTextureView(bool has_reference, const VulkanTexture* texture) const noexcept -> vk::ImageView {
	if (!has_reference) {
		return nullptr;
	}

	if (texture == nullptr) {
		return m_missing_texture.isReady() ? m_missing_texture.getView() : vk::ImageView {};
	}

	switch (texture->state()) {
		case IVulkanResource::UploadState::failed_load:
			return m_fail_load_texture.isReady() ? m_fail_load_texture.getView() : vk::ImageView {};
		case IVulkanResource::UploadState::failed_gpu:
			return m_fail_gpu_texture.isReady() ? m_fail_gpu_texture.getView() : vk::ImageView {};
		default: return m_missing_texture.isReady() ? m_missing_texture.getView() : vk::ImageView {};
	}
}

void VulkanRenderer::requestMaterialFrameSetRebuild() {
	std::lock_guard lock(m_pass_mutex);
	for (auto& [material, pass] : m_material_passes) {
		pass->markShadersDirty();
	}
}

void VulkanRenderer::cancelIrradianceBake() {
	if (m_irradiance_bake_cursor < 0) {
		return;
	}

	TOAST_INFO("Render", "Irradiance volume set changed mid-bake; cancelling so bases can be reassigned");
	m_irradiance_bake_cursor = -1;
}

void VulkanRenderer::beginDebugLineCollection(RenderFrame& frame) {
	std::scoped_lock lock(m_debug_line_mutex);
	frame.debug_line_vertices.insert(
	    frame.debug_line_vertices.end(), m_pending_debug_line_vertices.begin(), m_pending_debug_line_vertices.end()
	);
	m_pending_debug_line_vertices.clear();
	frame.debug_triangle_vertices.insert(
	    frame.debug_triangle_vertices.end(), m_pending_debug_triangle_vertices.begin(), m_pending_debug_triangle_vertices.end()
	);
	m_pending_debug_triangle_vertices.clear();
	m_collecting_debug_lines = true;
}

void VulkanRenderer::endDebugLineCollection() {
	std::scoped_lock lock(m_debug_line_mutex);
	m_collecting_debug_lines = false;
}

void VulkanRenderer::queueDebugLine(glm::vec3 a, glm::vec3 b, glm::vec4 color) {
	std::scoped_lock lock(m_debug_line_mutex);
	auto& vertices = m_collecting_debug_lines ? beginFrameBuild().debug_line_vertices : m_pending_debug_line_vertices;
	vertices.push_back({a, color});
	vertices.push_back({b, color});
}

void VulkanRenderer::queueDebugTriangle(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec4 color) {
	std::scoped_lock lock(m_debug_line_mutex);
	auto& vertices = m_collecting_debug_lines ? beginFrameBuild().debug_triangle_vertices : m_pending_debug_triangle_vertices;
	vertices.push_back({a, color});
	vertices.push_back({b, color});
	vertices.push_back({c, color});
}

void VulkanRenderer::setActiveCamera(Camera* camera) {
	m_requested_camera = camera;
	m_camera = m_camera_override != nullptr ? m_camera_override : camera;
}

void VulkanRenderer::setCameraOverride(Camera* camera) {
	m_camera_override = camera;
	m_camera = camera != nullptr ? camera : m_requested_camera;
}

void VulkanRenderer::forgetCamera(const Camera* camera) {
	if (m_camera == camera) {
		m_camera = nullptr;
	}
	if (m_requested_camera == camera) {
		m_requested_camera = nullptr;
	}
	if (m_camera_override == camera) {
		m_camera_override = nullptr;
	}
}

auto VulkanRenderer::setPostProcessPassEnabled(std::string_view name, bool enabled) -> bool {
	std::lock_guard lock(m_pass_mutex);
	for (auto& pass : postProcessPassList()) {
		if (pass->name() == name) {
			pass->setEnabled(enabled);
			return true;
		}
	}
	return false;
}

auto VulkanRenderer::ssrSettings() const -> PostProcessSettings::Ssr {
	const auto* frame = renderingFrame();
	auto settings = frame != nullptr ? frame->post_process.ssr : PostProcessSettings::Ssr {};
	if (const uint32_t steps = ssrOverrideSteps(); steps > 0) {
		settings.max_steps = steps;
		settings.stride = std::max(ssrOverrideReach(), 1.0f) / static_cast<float>(steps);
	}
	return settings;
}

auto VulkanRenderer::isPostProcessPassEnabled(std::string_view name) const -> bool {
	std::lock_guard lock(m_pass_mutex);
	for (const auto& pass : postProcessPassList()) {
		if (pass->name() == name) {
			return pass->isEnabled();
		}
	}
	return false;
}

void VulkanRenderer::addComputePass(std::unique_ptr<IComputePass> pass, i32 order) {
	m_registry->add(std::move(pass), order);
}

auto VulkanRenderer::applyResize(vk::Extent2D extent) -> void {
	if (extent.width == 0 || extent.height == 0) {
		return;
	}

	m_pending_resize_packed.store(detail::packExtent(extent), std::memory_order_release);
	m_frame_cv.notify_one();
}

void VulkanRenderer::setRenderScale(float scale) {
	scale = std::clamp(scale, 0.1f, 1.0f);
	if (m_render_scale.exchange(scale, std::memory_order_relaxed) != scale) {
		applyResize(m_output_target->getExtent());
	}
}

void VulkanRenderer::requestSettingValue(std::string path, toast::params::Value value) {
	const std::lock_guard lock(m_setting_request_mutex);
	m_setting_requests.emplace_back(std::move(path), std::move(value));
}

auto VulkanRenderer::renderExtent() const -> vk::Extent2D {
	const vk::Extent2D output = m_output_target->getExtent();
	const float scale = m_applied_render_scale.load(std::memory_order_relaxed);
	return {
	  std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(output.width) * scale))),
	  std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(output.height) * scale))),
	};
}

void VulkanRenderer::stop() {
	ZoneScoped;
	const bool was_running = m_running.exchange(false, std::memory_order_acq_rel);
	if (!was_running) {
		return;
	}

	{
		// locked so notify cannot slip between the m_running check and the wait
		std::lock_guard lock(m_queue_mutex);
	}
	m_frame_cv.notify_all();

	if (m_render_thread.joinable()) {
		m_render_thread.join();
	}
	// after the render thread and before the device wait
	if (m_submit_thread.joinable()) {
		{
			const std::lock_guard lock(m_submit_mutex);
			m_submit_stop = true;
		}
		m_submit_cv.notify_all();
		m_submit_thread.join();
	}

	while (m_pending_upload_builds.load(std::memory_order_acquire) > 0) {
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}

	if (m_core) {
		try {
			m_core->getDevice().waitIdle();
		} catch (const std::exception& e) {
			TOAST_ERROR("Render", "Device wait failed during shutdown, tearing down anyway: {}", e.what());
		}
		for (auto& frame : m_frames) {
			frame.retired.clear();
		}
		VideoTextures::shutdown();
		m_core->savePipelineCache();
	}

	m_gpu_timer.reset();

#ifdef TRACY_ENABLE
	if (m_tracy_vk_ctx != nullptr) {
		TracyVkDestroy(m_tracy_vk_ctx);
		m_tracy_vk_ctx = nullptr;
	}
#endif
}

VulkanRenderer::VulkanRenderer(const VulkanCore& core, std::unique_ptr<IOutputTarget> output_target) noexcept
    : m_core(&core),
      m_output_target(std::move(output_target)) {
	ZoneScoped;
	instance = this;
	setRetiredPassFlush([] {
		if (instance != nullptr) {
			instance->flushRetired();
		}
	});
	if (!m_output_target) {
		TOAST_CRITICAL("Render", "Toast Engine Error: VulkanRenderer requires an output target!");
	}

	if (k_frames_in_flight == 0) {
		TOAST_CRITICAL("Render", "Toast Engine Error: VulkanRenderer requires at least one frame in flight!");
	}

	TOAST_TRACE("Render", "Creating renderer with {} frame(s) in flight", k_frames_in_flight);
	core.loadPipelineCache();
	m_depth_format = selectDepthFormat(core);

	createGraphicsCommandPool();
	createTransferCommandPool();

	createUploadRing();
	createFrameContexts();
	createPerImageSync();
	createDepthResources();
	createSceneColorResources();
	const auto output_image_count = m_output_target->getImageCount();
	m_images_in_flight.assign(output_image_count, vk::Fence {});
	m_output_image_usage.assign(output_image_count, sync::Usage::none);

	createDescriptorPool();

	createFrameResources();

	createPresentResources();

	m_depth_prepass = std::make_unique<DepthPrepass>(*m_core, m_depth_format, m_output_target->getExtent());

	m_selection_outline = std::make_unique<SelectionOutline>(
	    *m_core, m_output_target->getColorFormat(), m_depth_format, m_output_target->getExtent()
	);

	m_skinning_pass = std::make_unique<SkinningPass>(*m_core);
	m_voxel_trace_scene = std::make_unique<VoxelTraceScene>(*m_core, k_frames_in_flight);

	if (m_core->isRayTracingSupported()) {
		m_ray_tracing_scene = std::make_unique<RayTracingScene>(*m_core, k_frames_in_flight);
		m_skinned_blas_pool = std::make_unique<SkinnedBlasPool>(*m_core);
		m_voxel_blas_cache = std::make_unique<VoxelBlasCache>(*m_core, k_frames_in_flight);
	}

	m_capture_listener.subscribe<event::CaptureFrame>([this](const auto&) {
		m_capture_frame_requested.store(true, std::memory_order_release);
		return true;
	});

	m_capture_listener.subscribe<event::SetDetailTexturePreview>([this](const auto& e) {
		if (e.uid.empty()) {
			setVoxelDetailPreview({});
		} else {
			setVoxelDetailPreview(assets::load<voxel::DetailTexture>(toast::UID(toast::UID::fromString(e.uid))));
		}
		return true;
	});

#if defined(TOAST_DEV_TOOLS)
	m_imgui_input_listener.subscribe<event::WindowMousePosition>([this](const auto& e) {
		m_imgui_mouse_pos = {e.x, e.y};
		return false;
	});
	m_imgui_input_listener.subscribe<event::WindowMouseLock>([this](const auto& e) {
		m_imgui_game_mouse_locked = e.locked;
		return false;
	});
	m_imgui_input_listener.subscribe<event::WindowMouseButton>([this](const auto& e) {
		int idx = -1;
		switch (e.button) {
			case 1: idx = 0; break;
			case 3: idx = 1; break;
			case 2: idx = 2; break;
			default: break;
		}
		if (idx >= 0) {
			m_imgui_mouse_down[static_cast<size_t>(idx)] = (e.action == 1);
		}
		return false;
	});
	m_imgui_input_listener.subscribe<event::WindowMouseScroll>([this](const auto& e) {
		m_imgui_wheel_x_accum += e.x;
		m_imgui_wheel_y_accum += e.y;
		return false;
	});
	m_imgui_input_listener.subscribe<event::WindowKey>([this](const auto& e) {
		m_imgui_key_events_accum.push_back({e.key, e.action != 0});
		if (e.key == k_key_f4 && e.action == event::window_input_pressed && m_game_view.load(std::memory_order_relaxed)) {
			toast::params::Registry::get().request(
			    std::string {k_debug_overlay_in_game}, toast::params::Value {toast::params::Scalar {!debugOverlayInGame()}}
			);
		}
		return false;
	});
	m_imgui_input_listener.subscribe<event::WindowChar>([this](const auto& e) {
		m_imgui_char_events_accum.push_back(e.key);
		return false;
	});
#endif

	m_hdr_listener.subscribe<event::WindowHdr>([this](const auto& e) {
		setDisplayHdr(e.enabled, e.sdr_white, e.headroom);
		return false;
	});

	m_render_mode_listener.subscribe<event::SetRenderMode>([this](const auto& e) {
		m_render_mode = e.mode;
		return true;
	});

	createDefaultTexture();

	m_asset_listener.subscribe<event::ClearUnusedAssets>([this] {
		m_pending_material_pass_clear.store(true, std::memory_order_release);
		return false;
	});
	m_asset_listener.subscribe<event::ShaderRecompiled>([this](const event::ShaderRecompiled&) {
		std::lock_guard lock(m_pass_mutex);
		for (auto& [material, pass] : m_material_passes) {
			pass->markShadersDirty();
		}
		return false;
	});
	m_asset_listener.subscribe<event::AssetReloaded>([this](const event::AssetReloaded& reloaded) {
		if (reloaded.type != "material") {
			return false;
		}
		std::lock_guard lock(m_pass_mutex);
		for (auto& [material, pass] : m_material_passes) {
			pass->markShadersDirty();
		}
		return false;
	});
}

VulkanRenderer::~VulkanRenderer() {
	stop();

	detail::clearCachedAssetHandles();
	setRetiredPassFlush(nullptr);
	instance = nullptr;
}

void VulkanRenderer::retire(std::shared_ptr<void> object) {
	if (object != nullptr) {
		std::lock_guard lock(m_retired_mutex);
		m_frames[m_current_frame].retired.push_back(std::move(object));
	}
}

void VulkanRenderer::flushRetired() {
	std::vector<std::shared_ptr<void>> doomed;
	{
		std::lock_guard lock(m_pass_mutex);
		doomed.swap(m_retiring_passes);
	}
	if (m_core) {
		try {
			m_core->getDevice().waitIdle();
		} catch (const std::exception&) { }
	}
	{
		std::lock_guard lock(m_retired_mutex);
		for (auto& frame : m_frames) {
			for (auto& object : frame.retired) {
				doomed.push_back(std::move(object));
			}
			frame.retired.clear();
		}
	}
	doomed.clear();
}

auto VulkanRenderer::listPasses() -> std::vector<PassInfo> {
	std::lock_guard lock(m_pass_mutex);
	std::vector<PassInfo> out;
	out.reserve(m_material_passes.size());
	for (auto& [material, pass] : m_material_passes) {
		out.push_back(PassInfo {.name = std::string(pass->name()), .enabled = pass->isEnabled()});
	}
	for (auto& pass : renderPassList()) {
		out.push_back(PassInfo {.name = std::string(pass->name()), .enabled = pass->isEnabled()});
	}
	for (auto& pass : postProcessPassList()) {
		out.push_back(PassInfo {.name = std::string(pass->name()), .enabled = pass->isEnabled()});
	}
	return out;
}

void VulkanRenderer::setPassEnabled(std::string_view name, bool enabled) {
	std::lock_guard lock(m_pass_mutex);
	for (auto& [material, pass] : m_material_passes) {
		if (pass->name() == name) {
			pass->setEnabled(enabled);
		}
	}
	for (auto& pass : renderPassList()) {
		if (pass->name() == name) {
			pass->setEnabled(enabled);
		}
	}
	for (auto& pass : postProcessPassList()) {
		if (pass->name() == name) {
			pass->setEnabled(enabled);
		}
	}
}

void VulkanRenderer::start() noexcept {
	TOAST_TRACE("Render", "Starting renderer");

	m_running.store(true, std::memory_order_release);

	m_submit_stop = false;
	m_submit_thread = std::thread([this] { submitThreadMain(); });
	m_render_thread = std::thread([this] { mainRenderThread(); });
}

void VulkanRenderer::flushSubmissions() {
	std::unique_lock lock(m_submit_mutex);
	m_submit_idle_cv.wait(lock, [this] { return m_submit_queue.empty() && !m_submit_busy; });
}

void VulkanRenderer::waitGpuIdle() {
	flushSubmissions();
	m_core->getDevice().waitIdle();
}

void VulkanRenderer::setRenderingPaused(bool paused) noexcept {
	{
		// under the queue lock so the render thread cannot miss the wake up
		std::lock_guard lock(m_queue_mutex);
		m_rendering_paused.store(paused, std::memory_order_release);
	}
	m_frame_cv.notify_all();
}

void VulkanRenderer::setGameView(bool game_view) {
	m_game_view.store(game_view, std::memory_order_relaxed);
	const bool owns = game_view && debugWindowsVisible() && debugOverlayInGame();
	if (owns != m_debug_overlay_owns_cursor.load(std::memory_order_relaxed)) {
		event::send<event::DebugOverlayCursor>(owns);
		m_debug_overlay_owns_cursor.store(owns, std::memory_order_release);
	}
}

void VulkanRenderer::registerMeshNodeProxy(MeshNode* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_mesh_proxy_mutex);
	if (!std::ranges::contains(m_mesh_proxy_nodes, node)) {
		m_mesh_proxy_nodes.push_back(node);
	}
}

void VulkanRenderer::unregisterMeshNodeProxy(MeshNode* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_mesh_proxy_mutex);
	std::erase(m_mesh_proxy_nodes, node);
}

void VulkanRenderer::registerReflectionProbeProxy(ReflectionProbe* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	if (!std::ranges::contains(m_reflection_probe_nodes, node)) {
		m_reflection_probe_nodes.push_back(node);
	}
}

void VulkanRenderer::unregisterReflectionProbeProxy(ReflectionProbe* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	std::erase(m_reflection_probe_nodes, node);
	m_probe_load_attempted.erase(node);
}

void VulkanRenderer::registerIrradianceVolumeProxy(IrradianceVolume* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	if (!std::ranges::contains(m_irradiance_volume_nodes, node)) {
		m_irradiance_volume_nodes.push_back(node);
		cancelIrradianceBake();
	}
}

void VulkanRenderer::unregisterIrradianceVolumeProxy(IrradianceVolume* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	std::erase(m_irradiance_volume_nodes, node);
	m_irradiance_load_attempted.erase(node);
	m_irradiance_baked_keys.erase(node);
	cancelIrradianceBake();
}

void VulkanRenderer::registerPostProcessVolumeProxy(PostProcessVolume* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	if (!std::ranges::contains(m_post_process_volume_nodes, node)) {
		m_post_process_volume_nodes.push_back(node);
	}
}

void VulkanRenderer::unregisterPostProcessVolumeProxy(PostProcessVolume* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	std::erase(m_post_process_volume_nodes, node);
}

void VulkanRenderer::registerFogVolumeProxy(FogVolume* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	if (!std::ranges::contains(m_fog_volume_nodes, node)) {
		m_fog_volume_nodes.push_back(node);
	}
}

void VulkanRenderer::unregisterFogVolumeProxy(FogVolume* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_reflection_probe_mutex);
	std::erase(m_fog_volume_nodes, node);
}

void VulkanRenderer::registerLightNodeProxy(Light* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_light_proxy_mutex);
	if (!std::ranges::contains(m_light_proxy_nodes, node)) {
		m_light_proxy_nodes.push_back(node);
	}
}

void VulkanRenderer::unregisterLightNodeProxy(Light* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_light_proxy_mutex);
	std::erase(m_light_proxy_nodes, node);
}

void VulkanRenderer::registerCameraNodeProxy(Camera* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_camera_proxy_mutex);
	if (!std::ranges::contains(m_camera_proxy_nodes, node)) {
		m_camera_proxy_nodes.push_back(node);
	}
}

void VulkanRenderer::unregisterCameraNodeProxy(Camera* node) {
	if (node == nullptr) {
		return;
	}

	std::scoped_lock lock(m_camera_proxy_mutex);
	std::erase(m_camera_proxy_nodes, node);
}

auto VulkanRenderer::applyResizeInternal(vk::Extent2D extent) -> void {
	ZoneScoped;
	if (!m_output_target->isPresentable()) {
		uint64_t expected = k_no_pending_resize;
		m_pending_resize_packed.compare_exchange_strong(expected, detail::packExtent(extent), std::memory_order_acq_rel);
		return;
	}

	// queued frames would present into the swapchain being replaced
	waitGpuIdle();
	publishCompletedFrames();
	m_pending_publish.clear();
	m_applied_render_scale.store(m_render_scale.load(std::memory_order_relaxed), std::memory_order_relaxed);
	for (auto& frame : m_frames) {
		frame.has_submitted = false;
	}
	try {
		m_output_target->recreate(extent);
		const vk::Extent2D actual_extent = m_output_target->getExtent();
		const auto image_count = m_output_target->getImageCount();
		m_images_in_flight.assign(image_count, vk::Fence {});
		m_output_image_usage.assign(image_count, sync::Usage::none);
		createPerImageSync();
		createDepthResources();
		createSceneColorResources();
		if (m_selection_outline != nullptr) {
			m_selection_outline->onResize(actual_extent);
		}

		{
			std::lock_guard lock(m_pass_mutex);
			for (auto& pass : postProcessPassList()) {
				pass->onResize(pass->atOutputResolution() ? actual_extent : renderExtent());
			}
		}
		if (m_voxel_pass != nullptr) {
			m_voxel_pass->onTargetsRecreated();
		}
		bumpTargetGeneration();
		m_current_frame = 0;
	} catch (const std::exception& e) { TOAST_CRITICAL("Render", "Failed to recreate output target on resize: {}", e.what()); }
}

void VulkanRenderer::setPassRegistry(PassRegistry* registry) {
	m_registry = registry;
	m_registry->setRetireSink([this](std::shared_ptr<void> pass) {
		std::lock_guard lock(m_pass_mutex);
		m_retiring_passes.push_back(std::move(pass));
	});
}

void VulkanRenderer::addRenderPass(std::unique_ptr<IRenderPass> pass, i32 order) {
	m_registry->add(std::move(pass), order);
}

void VulkanRenderer::removeRenderPass(const IRenderPass* pass) {
	const auto snapshot = m_registry->renderPasses();
	for (const auto& entry : *snapshot) {
		if (entry.pass.get() == pass) {
			m_registry->remove(PassHandle {entry.id});
			return;
		}
	}
}

void VulkanRenderer::addPostProcessPass(std::unique_ptr<IPostProcessPass> pass, i32 order) {
	m_registry->add(std::move(pass), order);
}

auto VulkanRenderer::renderPassList() const -> std::vector<std::shared_ptr<IRenderPass>> {
	std::vector<std::shared_ptr<IRenderPass>> out;
	if (m_registry != nullptr) {
		for (const auto& entry : *m_registry->renderPasses()) {
			out.push_back(entry.pass);
		}
	}
	return out;
}

auto VulkanRenderer::postProcessPassList() const -> std::vector<std::shared_ptr<IPostProcessPass>> {
	std::vector<std::shared_ptr<IPostProcessPass>> out;
	if (m_registry != nullptr) {
		for (const auto& entry : *m_registry->postProcessPasses()) {
			out.push_back(entry.pass);
		}
	}
	return out;
}

auto VulkanRenderer::computePassList() const -> std::vector<std::shared_ptr<IComputePass>> {
	std::vector<std::shared_ptr<IComputePass>> out;
	if (m_registry != nullptr) {
		for (const auto& entry : *m_registry->computePasses()) {
			out.push_back(entry.pass);
		}
	}
	return out;
}

}
