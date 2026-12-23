/**
 * @file camera.hpp
 * @author Xein
 * @date 22 Jun 2026
 */

#pragma once

#include "renderer/fwd.hpp"
#include "toast/events/signals.hpp"

#include <toast/world/node_3d.hpp>

namespace renderer {

struct Ray {
	glm::vec3 origin;
	glm::vec3 direction;
};

class [[ToastNode, Icon("Camera")]] VOXEL_API Camera : public toast::Node3D {
	friend class CameraController;
	friend class CameraDirector;

public:
	Camera() = default;

	~Camera() override;

public:
	[[Reflect, Unit("°")]]
	float fov = 75.f;

	/// Uses a parallel projection sized by ortho_height instead of the perspective fov.
	[[Reflect]]
	bool orthographic = false;

	/// Metres visible vertically when orthographic is on; the width follows the aspect ratio.
	[[Reflect, Unit("m")]]
	float ortho_height = 10.f;

	/// Near clip distance in metres. An orthographic camera ignores it and clips at depth::orthographicNear(), behind it.
	[[Reflect, Unit("m")]]
	float near_plane = 0.01f;

	[[Reflect, Unit("m")]]
	float far_plane = 5000.f;

	void setActiveCamera();

	[[nodiscard]]
	auto isMainCamera() const noexcept -> bool {
		return m_is_main_camera;
	}

	[[nodiscard]]
	auto getView() const -> glm::mat4;
	[[nodiscard]]
	auto getProjection(float aspect) const -> glm::mat4;

	[[nodiscard]]
	auto screenPointToRay(glm::vec2 screen_px, glm::vec2 viewport_size) const noexcept -> Ray;

	signals::Signal<toast::Box<toast::Node>> set_as_main;

private:
	void updateInspectorMessages() override;
	void begin();
	void end();
	void onEnable();
	void onDisable();

	[[Reflect, Name("Is Main Camera?")]]
	bool m_is_main_camera = false;

	[[Reflect, ReadOnly]]
	bool m_is_active = false;

	bool m_registered_proxy = false;
};
}
