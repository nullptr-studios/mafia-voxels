#include "renderer/lua_bindings.hpp"

#include "renderer/gpu.hpp"
#include "renderer/passes.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <toast/scripting/lua.hpp>

namespace renderer {

void bindLua(toast::lua::Namespace ns) {
	ns.function("passes", [] {
		std::vector<std::string> names;
		for (const auto& pass : listPasses()) {
			names.push_back(pass.name + " (" + pass.kind + (pass.enabled ? ", on)" : ", off)"));
		}
		return names;
	});

	ns.function("setPassEnabled", [](const std::string& name, bool enabled) { return setPassEnabled(name, enabled); });

	ns.function("supportsRayTracing", [] {
		const auto* gpu = renderer::gpu();
		return gpu != nullptr && gpu->rayTracingSupported();
	});

	ns.function("frameRateLimit", [] {
		auto* r = VulkanRenderer::instance;
		return r != nullptr ? r->frameRateLimit() : 0.0;
	});
	ns.function("setFrameRateLimit", [](f64 max_fps) {
		if (auto* r = VulkanRenderer::instance) {
			r->setFrameRateLimit(max_fps);
		}
	});

	ns.function("bakeReflectionProbes", [] {
		if (auto* r = VulkanRenderer::instance) {
			r->requestReflectionProbeBake();
		}
	});
	ns.function("bakeIrradianceVolumes", [] {
		if (auto* r = VulkanRenderer::instance) {
			r->requestIrradianceBake();
		}
	});
	ns.function("staleReflectionProbes", [] {
		auto* r = VulkanRenderer::instance;
		return static_cast<i64>(r != nullptr ? r->getStaleReflectionProbeCount() : 0U);
	});
	ns.function("staleIrradianceVolumes", [] {
		auto* r = VulkanRenderer::instance;
		return static_cast<i64>(r != nullptr ? r->getStaleIrradianceVolumeCount() : 0U);
	});
}

}
