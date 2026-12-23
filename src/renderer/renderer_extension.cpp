#include "renderer/core/vulkan_core.hpp"
#include "renderer/debris/debris_simulation.hpp"
#include "renderer/debug/debug_draw_service.hpp"
#include "renderer/debug/gizmo_service.hpp"
#include "renderer/gizmo/node_handles.hpp"
#include "renderer/gpu_impl.hpp"
#include "renderer/gpu_install.hpp"
#include "renderer/lua_bindings.hpp"
#include "renderer/node_aliases.hpp"
#include "renderer/nodes/camera_director.hpp"
#include "renderer/output/sdl_output_target.hpp"
#include "renderer/output/shared_texture_output_target.hpp"
#include "renderer/pass_registry.hpp"
#include "renderer/passes/debug/console_pass.hpp"
#include "renderer/passes/debug/debug_pass.hpp"
#include "renderer/passes/debug/grid_pass.hpp"
#include "renderer/passes/geometry/debris_pass.hpp"
#include "renderer/passes/geometry/voxel_pass.hpp"
#include "renderer/passes/lighting/cluster_lighting_pass.hpp"
#include "renderer/passes/lighting/environment_pass.hpp"
#include "renderer/passes/lighting/gi_clipmap_pass.hpp"
#include "renderer/passes/lighting/reflection_probe_pass.hpp"
#include "renderer/passes/lighting/shadow_pass.hpp"
#include "renderer/passes/lighting/ssao_pass.hpp"
#include "renderer/passes/lighting/ssr_pass.hpp"
#include "renderer/passes/lighting/traced_shadow_pass.hpp"
#include "renderer/passes/lighting/traced_specular_pass.hpp"
#include "renderer/passes/lighting/volumetric_pass.hpp"
#include "renderer/passes/post/bloom_pass.hpp"
#include "renderer/passes/post/fxaa_pass.hpp"
#include "renderer/passes/post/lens_flare_pass.hpp"
#include "renderer/passes/post/motion_blur_pass.hpp"
#include "renderer/passes/post/taa_pass.hpp"
#include "renderer/passes/post/tonemap_pass.hpp"
#include "renderer/scene_state.hpp"
#include "renderer/settings/renderer_params.hpp"
#include "renderer/settings/renderer_settings.hpp"
#include "renderer/shaders/shader_cache.hpp"
#include "renderer/shaders/shader_compiler.hpp"
#include "renderer/vulkan_renderer.hpp"
#include "voxel/nodes/voxel_node.hpp"
#ifndef VOXEL_NO_EDITOR
#include "renderer/editor_viewport.hpp"
#include "renderer/passes/debug/gizmo_draw_exchange.hpp"
#include "renderer/passes/debug/gizmo_pass.hpp"
#include "voxel/editor/voxel_editor.hpp"
#endif
#include "voxel/voxel_module.hpp"

#include <algorithm>
#include <cstdlib>
#include <future>
#include <memory>
#include <stb_image_write.h>
#include <thread>
#include <toast/events/listener.hpp>
#include <toast/extensions/extension.hpp>
#include <toast/log.hpp>
#include <toast/module.hpp>
#include <toast/run_mode.hpp>
#include <toast/services.hpp>
#include <toast/settings/console/console.hpp>
#include <toast/settings/console/model.hpp>
#include <toast/time.hpp>
#include <toast/window/window.hpp>
#include <toast/window/window_events.hpp>
#include <vector>

namespace renderer {

class GizmoDrawExchange;

namespace {

std::unique_ptr<VulkanCore> g_core_until_unload;
toast::ModuleId g_module;

void addScenePasses(
    const VulkanCore& core, VulkanRenderer& renderer, vk::Format color_format, vk::Format depth_format, vk::Extent2D extent,
    bool editor, const std::shared_ptr<GizmoDrawExchange>& gizmo
) {
	auto cluster_lighting_pass = std::make_unique<ClusterLightingPass>(core);
	const ClusterLightingPass* cluster_lighting = cluster_lighting_pass.get();
	renderer.setClusterLightingPass(cluster_lighting_pass.get());
	renderer.addComputePass(std::move(cluster_lighting_pass));

	auto shadow_pass = std::make_unique<ShadowPass>(core);
	renderer.setShadowPass(shadow_pass.get());
	renderer.addRenderPass(std::move(shadow_pass));

	auto environment_pass = std::make_unique<EnvironmentPass>(core, renderer.getSceneColorFormat(), depth_format);
	renderer.setEnvironmentPass(environment_pass.get());
	renderer.addRenderPass(std::move(environment_pass));

	auto reflection_probe_pass = std::make_unique<ReflectionProbePass>(core, renderer.getSceneColorFormat(), depth_format);
	renderer.setReflectionProbePass(reflection_probe_pass.get());
	renderer.addRenderPass(std::move(reflection_probe_pass));

	const auto scene_format = renderer.getSceneColorFormat();

	auto gi_clipmap_pass = std::make_unique<GiClipmapPass>(core, scene_format, extent);
	renderer.setGiClipmapPass(gi_clipmap_pass.get());

	auto voxel_pass = std::make_unique<VoxelPass>(core, scene_format, depth_format, extent);
	renderer.setVoxelPass(voxel_pass.get());
	renderer.addRenderPass(std::move(voxel_pass));

	auto debris = std::make_shared<DebrisSimulation>(voxel::debris::currentParams().max_particles);
	auto debris_pass = std::make_unique<DebrisPass>(core, renderer.getSceneColorFormat(), depth_format, extent, std::move(debris));
	renderer.setDebrisPass(debris_pass.get());
	renderer.addRenderPass(std::move(debris_pass));

	// first in the chain so the probes read depth before any post pass
	renderer.addPostProcessPass(std::move(gi_clipmap_pass));
	if (core.isRayTracingSupported()) {
		renderer.addPostProcessPass(std::make_unique<TracedShadowPass>(core, scene_format, extent));
	}
	renderer.addPostProcessPass(std::make_unique<SsaoPass>(core, scene_format, extent));
	auto traced_specular = std::make_unique<TracedSpecularPass>(core, scene_format, extent);
	renderer.setTracedSpecularPass(traced_specular.get());
	renderer.addPostProcessPass(std::move(traced_specular));
	renderer.addPostProcessPass(std::make_unique<SsrPass>(core, scene_format, extent));
	renderer.addPostProcessPass(std::make_unique<VolumetricPass>(core, scene_format, extent));
	auto taa = std::make_unique<TaaPass>(core, scene_format, extent);
	renderer.setTaaPass(taa.get());
	renderer.addPostProcessPass(std::move(taa));
	renderer.addPostProcessPass(std::make_unique<MotionBlurPass>(core, scene_format, extent));
	renderer.addPostProcessPass(std::make_unique<LensFlarePass>(core, scene_format, extent));
	renderer.addPostProcessPass(std::make_unique<BloomPass>(core, scene_format, extent));
	renderer.addPostProcessPass(std::make_unique<TonemapPass>(core, color_format, extent));
	renderer.addPostProcessPass(std::make_unique<FxaaPass>(core, color_format, extent));

	if (editor) {
		renderer.addRenderPass(std::make_unique<GridPass>(core, color_format, depth_format, extent));
	}
#ifndef VOXEL_NO_EDITOR
	if (editor) {
		// after the scene and before the rmlui overlays at 10 and 20
		renderer.addRenderPass(std::make_unique<GizmoPass>(core, color_format, depth_format, extent, gizmo), 5);
	}
#else
	(void)gizmo;
#endif

#if defined(TOAST_DEV_TOOLS)
	auto debug_pass = std::make_unique<DebugPass>(core, color_format, depth_format, extent, cluster_lighting);
	// above the UI since rmlui overlay passes sit at 10 and 20
	renderer.addRenderPass(std::move(debug_pass), 100);
#else
	(void)cluster_lighting;
#endif
	renderer.addRenderPass(std::make_unique<ConsolePass>(core, color_format, depth_format), 200);
}

class RendererExtension : public toast::Extension {
public:
	void init(toast::ExtensionContext& ctx) override {
		TOAST_INFO("Renderer", "{} {} is starting", ctx.manifest().name, ctx.manifest().versionString());

		registerNodeAliases();
		bindLua(ctx.lua().sub("renderer"));
		m_voxel.init(ctx);
		registerNodeHandles();
		ShaderCache::create();
		g_module = toast::currentModule();
		toast::onModuleUnload("renderer device", 600, [](toast::ModuleId module) {
			if (module == g_module) {
				g_core_until_unload.reset();
			}
		});

		m_passes = std::make_unique<PassRegistry>();
		PassRegistry::install(m_passes.get());
		m_scene = std::make_unique<SceneState>();
		SceneState::install(m_scene.get());
		m_cameras = std::make_unique<CameraDirector>();
		CameraDirector::install(m_cameras.get());

		// renderer.pass.<name> in the console turns the passes on and off
		toast::console::Console::get().setPassControl({
		  .list =
		      [] {
			      std::vector<std::pair<std::string, bool>> passes;
			      for (const PassInfo& pass : listPasses()) {
				      passes.emplace_back(pass.name, pass.enabled);
			      }
			      return passes;
		      },
		  .set = [](std::string_view name, bool enabled) { setPassEnabled(name, enabled); },
		});

		createCore();
		if (toast::window::native() != nullptr || toast::runMode() == toast::RunMode::editor) {
			createRenderer();
		}
	}

	void windowCreated(toast::ExtensionContext& /*ctx*/) override {
		if (!m_renderer) {
			createRenderer();
		}
	}

	void earlyTick(toast::ExtensionContext& /*ctx*/) override {
		// before the window polls so the splash sees its own close button
		if (m_renderer && m_reveal_pending) {
			revealGameWindow();
		} else if (m_renderer && m_editor) {
			updateEditorSplash();
		}
		voxel::VoxelNode::refreshQueuedVolumes();
#ifndef VOXEL_NO_EDITOR
		m_voxel_editor.update();
#endif
		if (m_cameras) {
			m_cameras->update();
		}
		if (!m_renderer && toast::window::native() != nullptr && !m_editor) {
			createRenderer();
		}
		if (m_renderer) {
			// before the input is polled so the wait does not age it
			m_renderer->waitForFrameSlot();
		}
	}

	void tick(toast::ExtensionContext& /*ctx*/) override {
		if (m_renderer) {
			if (!m_editor) {
				m_renderer->setGameView(true);
			}
			m_renderer->tick(static_cast<float>(Time::uptime()));
			dumpViewport();
		}
	}

	void unload(toast::ExtensionContext& /*ctx*/) override {
		toast::console::Console::get().setPassControl({});
#ifndef VOXEL_NO_EDITOR
		m_voxel_editor.unload();
#endif
		m_voxel.unload();
	}

	/// TOAST_RENDERER_DUMP=<file.png>: the editor viewport writes what it drew after 120 frames, to see a headless run
	void dumpViewport() {
		static const char* path = std::getenv("TOAST_RENDERER_DUMP");
		auto* target = m_renderer
		                   ? dynamic_cast<SharedTextureOutputTarget*>(const_cast<IOutputTarget*>(&m_renderer->getOutputTarget()))
		                   : nullptr;
		if (path == nullptr || target == nullptr || m_dump_done) {
			return;
		}
		++m_frames;
		if (m_frames == 120) {
			target->requestReadback();
		} else if (m_frames > 120 && m_frames < 400) {
			std::vector<u8> pixels(1080U * 720U * 4U);
			ViewportFrameDesc desc {};
			if (target->copyLatestFrame(pixels.data(), static_cast<u32>(pixels.size()), &desc) == 1) {
				// BGRA to RGBA
				for (usize i = 0; i + 3 < pixels.size(); i += 4) {
					std::swap(pixels[i], pixels[i + 2]);
					pixels[i + 3] = 255;
				}
				stbi_write_png(
				    path, static_cast<int>(desc.width), static_cast<int>(desc.height), 4, pixels.data(), static_cast<int>(desc.row_pitch)
				);
				TOAST_INFO("Renderer", "viewport written to {}", path);
				m_dump_done = true;
			}
		}
	}

	void destroy(toast::ExtensionContext& /*ctx*/) override {
		m_voxel.destroy();
		destroyRenderer();
		if (m_core) {
			m_core->getDevice().waitIdle();
		}
		// the public functions turn into no-ops before what they reach is gone
		CameraDirector::install(nullptr);
		PassRegistry::install(nullptr);
		SceneState::install(nullptr);
		m_cameras.reset();
		m_passes.reset();
		m_scene.reset();
		g_core_until_unload = std::move(m_core);
		ShaderCache::destroy();
	}

private:
	void createCore() {
		// headless never starts SDL video and SDL crashes asking for surface extensions
		std::vector<const char*> instance_extensions;
		std::vector<const char*> device_extensions;
		if (toast::window::native() != nullptr) {
			instance_extensions = SDLOutputTarget::getRequiredInstanceExtensions();
			device_extensions = SDLOutputTarget::getRequiredDeviceExtensions();
			m_core_has_surface = true;
		}
		TOAST_INFO("Renderer", "creating the Vulkan core ({} instance extensions)", instance_extensions.size());
		m_core = std::make_unique<VulkanCore>(instance_extensions, device_extensions);
		TOAST_INFO("Renderer", "Vulkan core created");
	}

	void createRenderer() {
		if (m_core && !m_core_has_surface && toast::window::native() != nullptr) {
			TOAST_INFO("Renderer", "the window exists, the device is made again with the surface extensions");
			m_core->getDevice().waitIdle();
			m_core.reset();
		}
		if (!m_core) {
			createCore();
		}
		m_editor = toast::window::native() == nullptr;
		if (!m_editor) {
			toast::window::holdReveal();
			m_reveal_pending = true;
		}
		ShaderCompiler::setFullOptimization(true);
		ShaderCompiler::setMaxParallelCompiles(std::clamp<size_t>(std::thread::hardware_concurrency(), 2, 16));
		ShaderCache::get().compileAllAtStartup([this](const ShaderCache::StartupProgress& progress) {
			toast::window::startupProgress("Compiling shaders", progress.finished, progress.total, progress.compiling, m_editor);
		});
#ifndef VOXEL_NO_EDITOR
		// the gizmo pass draws what the editor viewport publishes here
		m_gizmo_exchange = m_editor ? std::make_shared<GizmoDrawExchange>() : nullptr;
#endif
		std::unique_ptr<IOutputTarget> output_target;
		toast::window::DisplayHdr hdr {};
		if (m_editor) {
			output_target = std::make_unique<SharedTextureOutputTarget>(*m_core, vk::Extent2D(1080, 720));
		} else {
			hdr = toast::window::displayHdr();
			const bool prefer_hdr = hdr.enabled && rendererParams().display_hdr;
			TOAST_INFO(
			    "Renderer",
			    "display HDR {} (SDR white {:.2f}, headroom {:.2f}), HDR output {}",
			    hdr.enabled ? "on" : "off",
			    hdr.sdr_white,
			    hdr.headroom,
			    prefer_hdr ? "requested" : "off"
			);
			output_target = std::make_unique<SDLOutputTarget>(*m_core, SDLOutputTarget::queryExtent(), prefer_hdr);
		}
		const auto extent = output_target->getExtent();
		const auto color_format = output_target->getColorFormat();
		const auto depth_format = VulkanRenderer::selectDepthFormat(*m_core);

		m_renderer = std::make_unique<VulkanRenderer>(*m_core, std::move(output_target));
		m_renderer->setPassRegistry(m_passes.get());
		m_renderer->setDisplayHdr(hdr.enabled, hdr.sdr_white, hdr.headroom);
		auto scene_passes = std::async(std::launch::async, [&] {
			addScenePasses(*m_core, *m_renderer, color_format, depth_format, extent, m_editor, m_gizmo_exchange);
		});
		while (scene_passes.wait_for(std::chrono::milliseconds(30)) != std::future_status::ready) {
			updatePipelineSplash();
		}
		scene_passes.get();
		m_splash_built = pipelinesBuilt();
		m_splash_last_build = std::chrono::steady_clock::now();
		m_editor_splash_open = m_editor;
		m_renderer->setDebugDrawEnabled(m_editor);
		m_renderer->setFrameRateLimit(240.0);
		registerRendererSettings(*m_renderer);
		m_renderer->start();

		m_gpu = std::make_unique<GpuImpl>(*m_core, *m_renderer);
		detail::installGpu(m_gpu.get());
		m_debug_draw = std::make_unique<DebugDrawService>();
		toast::services::provide<toast::debug::IDebugDraw>(m_debug_draw.get());
		m_gizmos = std::make_unique<GizmoService>();
		toast::services::provide<toast::gizmo::IGizmos>(m_gizmos.get());
#ifndef VOXEL_NO_EDITOR
		// only the editor draws into a shared texture, a game window has no editor viewport
		if (m_editor) {
			m_viewport = std::make_unique<EditorViewport>(m_gizmo_exchange);
			toast::services::provide<editor::IViewport>(m_viewport.get());
		}
#endif
		m_listener.subscribe<event::WindowResize>([this](const event::WindowResize& e) {
			if (m_renderer && e.width > 0 && e.height > 0) {
				m_renderer->applyResize({static_cast<u32>(e.width), static_cast<u32>(e.height)});
			}
			return false;
		});
		m_listener.subscribe<event::WindowFocus>([this](const event::WindowFocus& e) {
			// in the editor this is the viewport gaining or losing keyboard focus (what a game would see), not the app
			// going to the background: clicking the Inspector sent it and the viewport dropped to the unfocused cap while
			// in use. The editor reports real window focus through EditorViewport::setWindowState instead
			if (toast::runMode() == toast::RunMode::editor) {
				return false;
			}
			if (m_renderer) {
				m_renderer->setApplicationFocused(e.focused);
			}
			return false;
		});
		TOAST_INFO("Renderer", "renderer started at {}x{}", extent.width, extent.height);
	}

	void updatePipelineSplash() {
		const PipelineBuildActivity activity = pipelineBuildActivity();
		toast::window::startupProgress("Compiling pipelines", static_cast<size_t>(activity.built), 0, activity.building, m_editor);
		m_splash_built = activity.built;
		m_splash_last_build = std::chrono::steady_clock::now();
	}

	void revealGameWindow() {
		constexpr auto k_quiet_reveal = std::chrono::seconds(10);
		const auto now = std::chrono::steady_clock::now();
		const PipelineBuildActivity activity = pipelineBuildActivity();
		if (activity.built != m_splash_built || !activity.building.empty()) {
			m_splash_built = activity.built;
			m_splash_last_build = now;
		}
		const bool quiet = activity.building.empty() && now - m_splash_last_build > k_quiet_reveal;
		if (!m_renderer->pipelinesSettled() && !quiet) {
			toast::window::startupProgress("Compiling pipelines", static_cast<size_t>(activity.built), 0, activity.building, false);
			return;
		}
		m_reveal_pending = false;
		toast::window::show();
		// the levels are read again now that the window shows
		const toast::window::DisplayHdr hdr = toast::window::displayHdr();
		m_renderer->setDisplayHdr(hdr.enabled, hdr.sdr_white, hdr.headroom);
	}

	void updateEditorSplash() {
		constexpr auto k_quiet_close = std::chrono::milliseconds(500);
		const auto now = std::chrono::steady_clock::now();
		const PipelineBuildActivity activity = pipelineBuildActivity();
		if (!activity.building.empty()) {
			m_splash_last_build = now;
			m_editor_splash_open = true;
		}
		if (!m_editor_splash_open) {
			return;
		}
		if (now - m_splash_last_build > k_quiet_close) {
			toast::window::endStartupProgress();
			m_editor_splash_open = false;
			return;
		}
		toast::window::startupProgress("Compiling pipelines", static_cast<size_t>(activity.built), 0, activity.building, true);
	}

	void destroyRenderer() {
		if (m_reveal_pending) {
			// the window must not stay hidden without a renderer to show it
			m_reveal_pending = false;
			toast::window::show();
		}
		if (m_editor_splash_open) {
			toast::window::endStartupProgress();
			m_editor_splash_open = false;
		}
		if (!m_renderer) {
			return;
		}
		m_listener.unsubscribe<event::WindowResize>("unnamed");
		m_listener.unsubscribe<event::WindowFocus>("unnamed");
#ifndef VOXEL_NO_EDITOR
		if (m_viewport) {
			toast::services::withdraw<editor::IViewport>(m_viewport.get());
			m_viewport.reset();
		}
#endif
		toast::services::withdraw<toast::gizmo::IGizmos>(m_gizmos.get());
		m_gizmos.reset();
		toast::services::withdraw<toast::debug::IDebugDraw>(m_debug_draw.get());
		m_debug_draw.reset();
		detail::installGpu(nullptr);
		m_gpu.reset();
		m_renderer->stop();
		m_core->getDevice().waitIdle();
		// the passes go before the renderer they were built for
		if (m_passes) {
			m_passes->removeAll();
		}
		m_renderer.reset();
		m_gizmo_exchange.reset();
	}

	voxel::VoxelModule m_voxel;
	std::unique_ptr<VulkanCore> m_core;
	bool m_core_has_surface = false;
	bool m_editor = false;
	bool m_dump_done = false;
	bool m_reveal_pending = false;
	bool m_editor_splash_open = false;
	u64 m_splash_built = 0;
	std::chrono::steady_clock::time_point m_splash_last_build;
	u32 m_frames = 0;
	std::unique_ptr<VulkanRenderer> m_renderer;
	std::unique_ptr<GpuImpl> m_gpu;
	std::unique_ptr<DebugDrawService> m_debug_draw;
	std::unique_ptr<GizmoService> m_gizmos;
#ifndef VOXEL_NO_EDITOR
	std::unique_ptr<EditorViewport> m_viewport;
	voxel::VoxelEditor m_voxel_editor;
#endif
	// shared by the gizmo pass and the editor viewport, editor only
	std::shared_ptr<GizmoDrawExchange> m_gizmo_exchange;
	event::Listener m_listener;
	std::unique_ptr<PassRegistry> m_passes;
	std::unique_ptr<SceneState> m_scene;
	std::unique_ptr<CameraDirector> m_cameras;
};

}

}

TOAST_EXTENSION(renderer::RendererExtension)
