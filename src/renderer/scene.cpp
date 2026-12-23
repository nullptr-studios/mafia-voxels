#include "renderer/scene.hpp"

#include "renderer/scene_state.hpp"

#include <atomic>
#include <toast/world/node_3d.hpp>

namespace renderer {

namespace {
std::atomic<SceneState*> g_state {nullptr};
}

SceneState::SceneState() {
	toast::onModuleUnload("renderer scene", 50, [](toast::ModuleId module) {
		if (auto* state = SceneState::current()) {
			state->removeModule(module);
		}
	});
}

SceneState::~SceneState() {
	if (current() == this) {
		install(nullptr);
	}
}

void SceneState::install(SceneState* state) noexcept {
	g_state.store(state, std::memory_order_release);
}

auto SceneState::current() noexcept -> SceneState* {
	return g_state.load(std::memory_order_acquire);
}

void SceneState::setPose(const toast::Node3D& node, const glm::mat4& world) {
	std::scoped_lock lock(m_mutex);
	m_poses.insert_or_assign(&node, Pose {world, toast::currentModule()});
}

void SceneState::clearPose(const toast::Node3D& node) {
	std::scoped_lock lock(m_mutex);
	m_poses.erase(&node);
}

auto SceneState::pose(const toast::Node3D& node) const -> std::optional<glm::mat4> {
	std::scoped_lock lock(m_mutex);
	const auto it = m_poses.find(&node);
	return it != m_poses.end() ? std::optional {it->second.world} : std::nullopt;
}

void SceneState::setCamera(const toast::INodeOwner& owner, toast::Node3D& camera) {
	std::scoped_lock lock(m_mutex);
	m_cameras.insert_or_assign(&owner, Camera {&camera, toast::currentModule()});
}

void SceneState::clearCamera(const toast::INodeOwner& owner, const toast::Node3D* only_if) {
	std::scoped_lock lock(m_mutex);
	const auto it = m_cameras.find(&owner);
	if (it != m_cameras.end() && (only_if == nullptr || it->second.node == only_if)) {
		m_cameras.erase(it);
	}
}

auto SceneState::camera(const toast::INodeOwner& owner) const -> toast::Node3D* {
	std::scoped_lock lock(m_mutex);
	const auto it = m_cameras.find(&owner);
	return it != m_cameras.end() ? it->second.node : nullptr;
}

auto SceneState::anyCamera() const -> toast::Node3D* {
	std::scoped_lock lock(m_mutex);
	return m_cameras.empty() ? nullptr : m_cameras.begin()->second.node;
}

void SceneState::removeModule(toast::ModuleId module) {
	std::scoped_lock lock(m_mutex);
	std::erase_if(m_poses, [&](const auto& entry) { return entry.second.module == module; });
	std::erase_if(m_cameras, [&](const auto& entry) { return entry.second.module == module; });
}

void setPoseOverride(const toast::Node3D& node, const glm::mat4& world) {
	if (auto* state = SceneState::current()) {
		state->setPose(node, world);
	}
}

void clearPoseOverride(const toast::Node3D& node) {
	if (auto* state = SceneState::current()) {
		state->clearPose(node);
	}
}

auto poseOverride(const toast::Node3D& node) -> std::optional<glm::mat4> {
	auto* state = SceneState::current();
	return state ? state->pose(node) : std::nullopt;
}

void setActiveCamera(const toast::INodeOwner& owner, toast::Node3D& camera) {
	if (auto* state = SceneState::current()) {
		state->setCamera(owner, camera);
	}
}

void clearActiveCamera(const toast::INodeOwner& owner, const toast::Node3D* only_if) {
	if (auto* state = SceneState::current()) {
		state->clearCamera(owner, only_if);
	}
}

auto activeCamera(const toast::INodeOwner& owner) -> toast::Node3D* {
	auto* state = SceneState::current();
	return state ? state->camera(owner) : nullptr;
}

auto renderPoseDeltaFor(const toast::Node& node) -> glm::mat4 {
	auto* state = SceneState::current();
	if (state == nullptr) {
		return glm::mat4(1.0F);
	}
	toast::Box<toast::Node> cursor = const_cast<toast::Node&>(node).box();
	while (cursor.exists()) {
		if (auto node3d = cursor.as<toast::Node3D>(); node3d.exists()) {
			if (const auto pose = state->pose(*node3d); pose.has_value()) {
				node3d->syncTransform();
				return *pose * glm::inverse(node3d->getWorldTransform());
			}
		}
		cursor = cursor->parent();
	}
	return glm::mat4(1.0F);
}

auto poseDelta(const toast::Node& node) -> glm::mat4 {
	return renderPoseDeltaFor(node);
}

}
