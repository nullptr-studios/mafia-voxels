/**
 * @file debug_draw_service.hpp
 * @author Xein
 * @date 7 Dec 2026
 */

#pragma once

#include <toast/debug/draw.hpp>

namespace renderer {

class DebugDrawService final : public toast::debug::IDebugDraw {
public:
	void line(glm::vec3 a, glm::vec3 b, glm::vec4 color, const toast::debug::Style& style) override;
	void arrow(glm::vec3 from, glm::vec3 to, glm::vec4 color, f32 head_size, const toast::debug::Style& style) override;
	void box(const glm::mat4& transform, glm::vec4 color, const toast::debug::Style& style) override;
	void sphere(glm::vec3 center, f32 radius, glm::vec4 color, const toast::debug::Style& style) override;
	void capsule(const glm::mat4& transform, f32 radius, f32 height, glm::vec4 color, const toast::debug::Style& style) override;
	void cone(
	    glm::vec3 apex, glm::vec3 direction, f32 length, f32 half_angle_degrees, glm::vec4 color, const toast::debug::Style& style
	) override;
	void frustum(const glm::mat4& view_projection, glm::vec4 color, const toast::debug::Style& style) override;
	void axes(const glm::mat4& transform, f32 size, const toast::debug::Style& style) override;
	void text(glm::vec3 position, std::string_view text, glm::vec4 color, const toast::debug::Style& style) override;
	void billboard(glm::vec3 position, f32 size, toast::UID texture, glm::vec4 tint, const toast::debug::Style& style) override;
	void mesh(toast::UID mesh, const glm::mat4& transform, glm::vec4 tint, const toast::debug::Style& style) override;
};

}
