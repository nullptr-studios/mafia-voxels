#include "renderer/debug/debug_draw_service.hpp"

#include "renderer/debug/debug_draw.hpp"

namespace renderer {

void DebugDrawService::line(glm::vec3 a, glm::vec3 b, glm::vec4 color, const toast::debug::Style& /*style*/) {
	debug::drawLine(a, b, color);
}

void DebugDrawService::arrow(glm::vec3 from, glm::vec3 to, glm::vec4 color, f32 head_size, const toast::debug::Style& /*style*/) {
	debug::drawArrow(from, to, color, head_size);
}

void DebugDrawService::box(const glm::mat4& transform, glm::vec4 color, const toast::debug::Style& style) {
	debug::drawShapeBox(transform, color, style.fill);
}

void DebugDrawService::sphere(glm::vec3 center, f32 radius, glm::vec4 color, const toast::debug::Style& style) {
	if (style.fill) {
		debug::drawSolidSphere(center, radius, color);
	} else {
		debug::drawSphere(center, radius, color, style.segments > 0 ? style.segments : 24);
	}
}

void DebugDrawService::capsule(
    const glm::mat4& transform, f32 radius, f32 height, glm::vec4 color, const toast::debug::Style& style
) {
	debug::drawCapsule(transform, radius, height, color, style.fill);
}

void DebugDrawService::cone(
    glm::vec3 apex, glm::vec3 direction, f32 length, f32 half_angle_degrees, glm::vec4 color, const toast::debug::Style& style
) {
	if (style.segments > 0) {
		debug::drawCone(apex, direction, length, half_angle_degrees, color, style.segments);
	} else {
		debug::drawCone(apex, direction, length, half_angle_degrees, color);
	}
}

void DebugDrawService::frustum(const glm::mat4& view_projection, glm::vec4 color, const toast::debug::Style& /*style*/) {
	debug::drawFrustumFromMatrix(view_projection, color);
}

void DebugDrawService::axes(const glm::mat4& transform, f32 size, const toast::debug::Style& /*style*/) {
	debug::drawAxes(glm::scale(transform, glm::vec3(size)));
}

void DebugDrawService::
    text(glm::vec3 /*position*/, std::string_view /*text*/, glm::vec4 /*color*/, const toast::debug::Style& /*style*/) { }

void DebugDrawService::
    billboard(glm::vec3 position, f32 size, toast::UID texture, glm::vec4 tint, const toast::debug::Style& /*style*/) {
	debug::drawBillboard(position, size, texture, tint);
}

void DebugDrawService::mesh(toast::UID mesh, const glm::mat4& transform, glm::vec4 tint, const toast::debug::Style& /*style*/) {
	debug::drawMesh(mesh, transform, tint);
}

}
