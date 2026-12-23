#include "renderer/viewport.hpp"

#include "renderer/scene.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <renderer/gpu.hpp>

namespace renderer::viewport {

namespace {
auto current() -> VulkanRenderer* {
	return VulkanRenderer::instance;
}
}

void setOwner(const toast::INodeOwner* owner) {
	if (auto* r = current()) {
		r->setRenderOwnerFilter(owner);
	}
}

void setSecondaryOwner(const toast::INodeOwner* owner, const glm::mat4& transform, const toast::Node* hidden) {
	if (auto* r = current()) {
		r->setSecondaryOwner(owner, transform, hidden);
	}
}

auto secondaryOwner() -> const toast::INodeOwner* {
	auto* r = current();
	return r != nullptr ? r->secondaryOwner() : nullptr;
}

void setOutlined(std::vector<u64> rids) {
	if (auto* r = current()) {
		r->setOutlinedNodes(std::move(rids));
	}
}

auto isOutlined(u64 rid) -> bool {
	const auto* r = current();
	return r != nullptr && r->isNodeOutlined(rid);
}

void setGameView(bool game_view) {
	if (auto* r = current()) {
		r->setGameView(game_view);
	}
}

void setDebugDrawEnabled(bool enabled) {
	if (auto* r = current()) {
		r->setDebugDrawEnabled(enabled);
	}
}

void setCameraOverride(Camera* camera) {
	if (auto* r = current()) {
		r->setCameraOverride(camera);
	}
}

auto size() -> glm::vec2 {
	const IGpu* gpu = renderer::gpu();
	if (gpu == nullptr) {
		return {0.0F, 0.0F};
	}
	const auto extent = gpu->outputExtent();
	return {static_cast<float>(extent.width), static_cast<float>(extent.height)};
}

auto activeCamera() -> Camera* {
	auto* r = current();
	return r != nullptr ? r->activeCamera() : nullptr;
}

}

namespace renderer {

auto drawnTransform(const toast::Node& node) -> std::optional<glm::mat4> {
	if (const auto* r = VulkanRenderer::instance) {
		const glm::mat4* transform = r->drawnOwnerTransform(node);
		return transform != nullptr ? std::optional<glm::mat4> {*transform} : std::nullopt;
	}
	return glm::mat4(1.0F);
}

}
