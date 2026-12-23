#include "renderer/nodes/camera_director.hpp"

#include "renderer/nodes/camera.hpp"
#include "renderer/nodes/camera_controller.hpp"
#include "renderer/scene.hpp"

#include <algorithm>
#include <atomic>
#include <toast/log.hpp>
#include <toast/world/node_owner.hpp>

namespace renderer {

namespace {

std::atomic<CameraDirector*> g_director {nullptr};

auto isLive(const toast::Node& node) -> bool {
	return node.enabled() && (node.state() == toast::NodeState::root || node.state() == toast::NodeState::global);
}

template<class T>
auto contains(const std::vector<toast::Box<T>>& list, const T& node) -> bool {
	return std::ranges::any_of(list, [&](const toast::Box<T>& box) { return box.exists() && box.rid() == node.box().rid(); });
}

template<class T>
void erase(std::vector<toast::Box<T>>& list, const T& node) {
	std::erase_if(list, [&](const toast::Box<T>& box) { return !box.exists() || box.rid() == node.box().rid(); });
}

}

CameraDirector::CameraDirector() = default;

CameraDirector::~CameraDirector() {
	if (current() == this) {
		install(nullptr);
	}
}

void CameraDirector::install(CameraDirector* director) noexcept {
	g_director.store(director, std::memory_order_release);
}

auto CameraDirector::current() noexcept -> CameraDirector* {
	return g_director.load(std::memory_order_acquire);
}

auto CameraDirector::state(toast::INodeOwner& owner) -> OwnerState& {
	return m_owners[&owner];
}

void CameraDirector::prune(toast::INodeOwner& owner) {
	const auto it = m_owners.find(&owner);
	if (it == m_owners.end()) {
		return;
	}
	const OwnerState& s = it->second;
	if (s.cameras.empty() && s.controllers.empty() && !s.active.exists() && !s.controller.exists()) {
		m_owners.erase(it);
	}
}

void CameraDirector::cameraStarted(toast::INodeOwner& owner, Camera& camera) {
	OwnerState& s = state(owner);
	if (!contains(s.cameras, camera)) {
		s.cameras.push_back(camera.box().as<Camera>());
	}
	if (camera.isMainCamera()) {
		setMain(owner, camera);
	} else {
		activate(owner, camera);
	}
}

void CameraDirector::cameraEnded(toast::INodeOwner& owner, Camera& camera) {
	deactivate(owner, camera);
	if (const auto it = m_owners.find(&owner); it != m_owners.end()) {
		erase(it->second.cameras, camera);
	}
	prune(owner);
}

void CameraDirector::activate(toast::INodeOwner& owner, Camera& camera) {
	if (!isLive(camera)) {
		return;
	}
	OwnerState& s = state(owner);
	if (s.controller.exists()) {
		s.controller->addCamera(camera);
		return;
	}
	if (s.active.exists()) {
		return;
	}
	s.active = camera.box().as<Camera>();
	camera.m_is_active = true;
	TOAST_INFO("World", "Active camera is now {} ({})", camera.name(), camera.uid());
	apply(owner);
}

void CameraDirector::setMain(toast::INodeOwner& owner, Camera& camera) {
	if (!isLive(camera)) {
		return;
	}
	OwnerState& s = state(owner);
	if (s.controller.exists()) {
		s.controller->addCamera(camera);
		s.controller->setActiveCamera(camera.box().as<Camera>());
		return;
	}
	if (s.active.exists()) {
		if (s.active.rid() == camera.box().rid()) {
			return;
		}
		s.active->m_is_active = false;
	}
	s.active = camera.box().as<Camera>();
	camera.m_is_active = true;
	TOAST_INFO("World", "Main camera {} ({}) is now the active camera", camera.name(), camera.uid());
	apply(owner);
}

void CameraDirector::deactivate(toast::INodeOwner& owner, Camera& camera) {
	const auto it = m_owners.find(&owner);
	if (it == m_owners.end()) {
		return;
	}
	OwnerState& s = it->second;
	if (s.controller.exists()) {
		s.controller->removeCamera(camera);
		return;
	}
	if (!s.active.exists() || s.active.rid() != camera.box().rid()) {
		return;
	}
	camera.m_is_active = false;
	s.active = {};
	erase(s.cameras, camera);
	findCamera(owner, s);
	apply(owner);
}

void CameraDirector::findCamera(toast::INodeOwner& owner, OwnerState& s) {
	if (s.controller.exists() || s.active.exists()) {
		return;
	}
	toast::Box<Camera> candidate;
	for (toast::Box<Camera> camera : s.cameras) {
		if (!camera.exists() || !isLive(*camera)) {
			continue;
		}
		if (camera->isMainCamera()) {
			candidate = camera;
			break;
		}
		if (!candidate.exists()) {
			candidate = camera;
		}
	}
	if (candidate.exists()) {
		activate(owner, *candidate);
	}
}

void CameraDirector::controllerStarted(toast::INodeOwner& owner, CameraController& controller) {
	OwnerState& s = state(owner);
	if (!contains(s.controllers, controller)) {
		s.controllers.push_back(controller.box().as<CameraController>());
	}
	activateController(owner, s, controller);
}

void CameraDirector::activateController(toast::INodeOwner& owner, OwnerState& s, CameraController& controller) {
	if (s.controller.exists() || !isLive(controller)) {
		return;
	}
	if (s.active.exists()) {
		s.active->m_is_active = false;
		s.active = {};
	}
	s.controller = controller.box().as<CameraController>();
	for (toast::Box<Camera> camera : s.cameras) {
		if (camera.exists() && isLive(*camera)) {
			s.controller->addCamera(*camera);
		}
	}
	apply(owner);
}

void CameraDirector::controllerEnded(toast::INodeOwner& owner, CameraController& controller) {
	const auto it = m_owners.find(&owner);
	if (it == m_owners.end()) {
		return;
	}
	OwnerState& s = it->second;
	erase(s.controllers, controller);
	if (!s.controller.exists() || s.controller.rid() != controller.box().rid()) {
		prune(owner);
		return;
	}
	s.controller = {};
	findController(owner, s);
	if (!s.controller.exists()) {
		findCamera(owner, s);
	}
	apply(owner);
	prune(owner);
}

void CameraDirector::findController(toast::INodeOwner& owner, OwnerState& s) {
	if (s.controller.exists()) {
		return;
	}
	for (toast::Box<CameraController> controller : s.controllers) {
		if (controller.exists() && isLive(*controller)) {
			activateController(owner, s, *controller);
			return;
		}
	}
}

void CameraDirector::apply(toast::INodeOwner& owner) {
	const auto it = m_owners.find(&owner);
	toast::Box<Camera> active;
	if (it != m_owners.end()) {
		OwnerState& s = it->second;
		active = s.controller.exists() ? s.controller->getActiveCamera() : s.active;
	}
	if (active.exists()) {
		setActiveCamera(owner, *active);
	} else {
		clearActiveCamera(owner);
	}
}

void CameraDirector::update() {
	for (auto& [owner_key, s] : m_owners) {
		auto& owner = *const_cast<toast::INodeOwner*>(owner_key);
		if (!s.controller.exists()) {
			findController(owner, s);
		}
		if (!s.controller.exists() && !s.active.exists()) {
			findCamera(owner, s);
		}
	}
}

auto CameraDirector::activeCamera(const toast::INodeOwner& owner) const -> toast::Box<Camera> {
	const auto it = m_owners.find(&owner);
	if (it == m_owners.end()) {
		return {};
	}
	OwnerState& s = const_cast<OwnerState&>(it->second);
	return s.controller.exists() ? s.controller->getActiveCamera() : s.active;
}

}
