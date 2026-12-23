/**
 * @file camera_controller.hpp
 * @author Xein
 * @date 22 Jul 2026
 */

#pragma once
#include "camera.hpp"
#include "renderer/fwd.hpp"
#include "toast/events/signals.hpp"

#include <glm/glm.hpp>
#include <limits>
#include <toast/world/node.hpp>

namespace renderer {

class toast::Node3D;

enum class TransitionType : uint8_t {
	linear = 0,
	spherical = 1,
};

class [[ToastNode, Icon("Camera")]] VOXEL_API CameraController : public toast::Node {
private:
	[[Reflect, ReadOnly, Name("Active Camera")]]
	std::string m_active_camera_name;

public:
	[[Reflect]]
	void setActiveCamera(toast::Box<Camera> c);

	[[Reflect]]
	void setActiveCamera(toast::UID uid);

	[[Reflect]]
	void setActiveCamera(std::string_view name);

	[[Reflect]]
	auto getActiveCamera() -> toast::Box<Camera>;

	[[Reflect]]
	auto getActiveCameraIndex() -> uint8_t;

	[[Reflect]]
	bool do_transition = false;

	[[Reflect, Enum("Linear", "Spherical")]]
	TransitionType transition_type = TransitionType::linear;

	[[Reflect, Unit("s")]]
	float transition_time = 1.0f;

	[[Reflect, Unit("%"), Range(0, 50)]]
	float ease_in = 0.0f;

	[[Reflect, Unit("%"), Range(0, 50)]]
	float ease_out = 0.0f;

	[[Reflect, Name("Look At Target")]]
	toast::Box<toast::Node3D> look_target;

	[[Reflect, Button("Previous Camera")]]
	void prev();

	[[Reflect, Button("Next Camera")]]
	void next();

	void addCamera(Camera& camera);
	void removeCamera(Camera& camera);
	void clearCameras();

	signals::Signal<toast::Box<toast::Node>> main_camera_changed;

private:
	static constexpr uint8_t no_active_camera = std::numeric_limits<uint8_t>::max();

	std::vector<toast::Box<Camera>> m_cameras;
	uint8_t m_active_camera_index = no_active_camera;

	toast::Box<Camera> m_transition_camera;
	glm::vec3 m_transition_start = glm::vec3(0.0f);
	glm::vec3 m_transition_end = glm::vec3(0.0f);
	glm::vec3 m_transition_center = glm::vec3(0.0f);
	float m_transition_elapsed = 0.0f;
	float m_transition_duration = 0.0f;
	float m_transition_ease_in = 0.0f;
	float m_transition_ease_out = 0.0f;
	TransitionType m_transition_type = TransitionType::linear;
	bool m_transition_active = false;

	void init();
	void begin();
	void end();
	void onEnable();
	void onDisable();
	void tick();
	void stopTransition(bool restore_camera_position);
};

}
