#include "renderer/debris/debris_simulation.hpp"
#include "renderer/vulkan_renderer.hpp"
#include "voxel/debris.hpp"

namespace voxel::debris {

namespace {

DebrisParams g_params;

}

auto currentParams() -> const DebrisParams& {
	return g_params;
}

void setParams(const DebrisParams& params) {
	g_params = params;
	if (auto* simulation = renderer::DebrisSimulation::get()) {
		simulation->setParams(params);
	}
}

void spawn(std::span<const DebrisSpawn> spawns) {
	if (auto* simulation = renderer::DebrisSimulation::get()) {
		simulation->spawn(spawns);
	}
}

void push(std::span<const DebrisPush> pushes) {
	if (auto* simulation = renderer::DebrisSimulation::get()) {
		simulation->push(pushes);
	}
}

void step(u32 steps, f64 fixed_delta) {
	auto* simulation = renderer::DebrisSimulation::get();
	if (simulation == nullptr || steps == 0) {
		return;
	}
	const auto* vk_renderer = renderer::VulkanRenderer::instance;
	simulation->step(steps, fixed_delta, vk_renderer != nullptr ? vk_renderer->voxelCollisionWorld() : nullptr);
}

void setDisplayAlpha(f32 alpha, f64 fixed_delta) {
	if (auto* simulation = renderer::DebrisSimulation::get()) {
		simulation->setDisplayAlpha(alpha, fixed_delta);
	}
}

void clear() {
	if (auto* simulation = renderer::DebrisSimulation::get()) {
		simulation->clear();
	}
}

}
