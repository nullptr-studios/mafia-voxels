/**
 * @file camera_director.hpp
 * @author Xein
 * @date 30 Nov 2026
 */

#pragma once

#include "renderer/fwd.hpp"

#include <toast/world/box.hpp>
#include <unordered_map>
#include <vector>

namespace toast {
class INodeOwner;
}

namespace renderer {

class CameraDirector {
public:
	CameraDirector();
	~CameraDirector();

	CameraDirector(const CameraDirector&) = delete;
	auto operator=(const CameraDirector&) -> CameraDirector& = delete;

	static void install(CameraDirector* director) noexcept;
	[[nodiscard]]
	static auto current() noexcept -> CameraDirector*;

	void cameraStarted(toast::INodeOwner& owner, Camera& camera);
	void cameraEnded(toast::INodeOwner& owner, Camera& camera);

	void activate(toast::INodeOwner& owner, Camera& camera);
	void setMain(toast::INodeOwner& owner, Camera& camera);
	void deactivate(toast::INodeOwner& owner, Camera& camera);

	// controllers

	void controllerStarted(toast::INodeOwner& owner, CameraController& controller);
	void controllerEnded(toast::INodeOwner& owner, CameraController& controller);

	void apply(toast::INodeOwner& owner);

	[[nodiscard]]
	auto activeCamera(const toast::INodeOwner& owner) const -> toast::Box<Camera>;

	void update();

private:
	struct OwnerState {
		std::vector<toast::Box<Camera>> cameras;
		std::vector<toast::Box<CameraController>> controllers;
		toast::Box<Camera> active;
		toast::Box<CameraController> controller;
	};

	auto state(toast::INodeOwner& owner) -> OwnerState&;
	void prune(toast::INodeOwner& owner);
	void findCamera(toast::INodeOwner& owner, OwnerState& s);
	void findController(toast::INodeOwner& owner, OwnerState& s);
	void activateController(toast::INodeOwner& owner, OwnerState& s, CameraController& controller);

	std::unordered_map<const toast::INodeOwner*, OwnerState> m_owners;
};

}
