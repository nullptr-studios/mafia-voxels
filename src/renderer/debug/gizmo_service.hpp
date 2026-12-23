/**
 * @file gizmo_service.hpp
 * @author Xein
 * @date 8 Dec 2026
 */

#pragma once

#include <toast/debug/gizmo.hpp>
#include <unordered_map>

namespace renderer {

class GizmoService final : public toast::gizmo::IGizmos {
public:
	void setPointer(const toast::gizmo::Pointer& pointer) override;
	auto custom(u64 id, const toast::gizmo::Shape& shape) -> toast::gizmo::Result override;
	auto icon(u64 id, glm::vec3 position, toast::UID texture, glm::vec4 tint) -> bool override;
	void outline(toast::UID node, glm::vec4 color) override;
	[[nodiscard]]
	auto capturing() const -> bool override;
	[[nodiscard]]
	auto takeOutlines() -> std::vector<std::pair<toast::UID, glm::vec4>> override;
	[[nodiscard]]
	auto active() const -> bool override;

private:
	struct State {
		u64 frame = 0;
		toast::gizmo::Result result;
		i32 active = -1;
		glm::vec3 origin {0.0F};
		glm::vec3 previous {0.0F};
		f32 start_angle = 0.0F;
		f32 previous_angle = 0.0F;
		glm::vec2 start_pixel {0.0F};
		glm::vec2 previous_pixel {0.0F};
		glm::mat4 drag_inverse {1.0F};    // world to handle space when the drag started
		f32 drag_scale = 1.0F;            // the screen-size scale when the drag started
		bool moved = false;
	};

	toast::gizmo::Pointer m_pointer;
	bool m_previous_down = false;
	bool m_pressed = false;
	bool m_released = false;
	u64 m_frame = 0;
	bool m_hovering = false;
	bool m_dragging = false;
	bool m_next_hovering = false;
	bool m_next_dragging = false;
	std::unordered_map<u64, State> m_states;
	std::vector<std::pair<toast::UID, glm::vec4>> m_outlines;
};

}
