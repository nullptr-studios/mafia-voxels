// glm/gtx headers need this; set here so it never depends on include order
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif

#include "gizmo_service.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtx/norm.hpp>
#include <optional>
#include <renderer/nodes/camera.hpp>
#include <renderer/viewport.hpp>
#include <toast/debug/draw.hpp>

namespace renderer {

namespace {

using toast::gizmo::Constraint;
using toast::gizmo::Handle;
using toast::gizmo::Primitive;
using toast::gizmo::Result;
using toast::gizmo::Shape;

constexpr f32 k_pick_pixels = 8.0F;
constexpr f32 k_click_pixels = 3.0F;
constexpr f32 k_icon_pixels = 24.0F;
constexpr i32 k_ring_segments = 48;
constexpr u64 k_forget_after_frames = 120;

struct View {
	Camera* camera = nullptr;
	glm::vec2 size {0.0F};
	glm::vec3 position {0.0F};
	glm::vec3 forward {0.0F, 0.0F, -1.0F};
	f32 pixel_at_one = 0.0F;
};

auto currentView() -> std::optional<View> {
	View view;
	view.camera = viewport::activeCamera();
	view.size = viewport::size();
	if (view.camera == nullptr || view.size.x < 1.0F || view.size.y < 1.0F) {
		return std::nullopt;
	}
	const glm::mat4 inverse_view = glm::inverse(view.camera->getView());
	view.position = glm::vec3(inverse_view[3]);
	view.forward = glm::normalize(-glm::vec3(inverse_view[2]));
	view.pixel_at_one = 2.0F * std::tan(glm::radians(view.camera->fov) * 0.5F) / view.size.y;
	return view;
}

struct LocalRay {
	glm::vec3 o;
	glm::vec3 d;
};

using Hit = std::optional<f32>;

auto segmentHit(const LocalRay& r, glm::vec3 a, glm::vec3 b, f32 thickness) -> Hit {
	const glm::vec3 u = b - a;
	const glm::vec3 w = r.o - a;
	const f32 uu = glm::dot(u, u);
	const f32 ud = glm::dot(u, r.d);
	const f32 dd = glm::dot(r.d, r.d);
	const f32 uw = glm::dot(u, w);
	const f32 dw = glm::dot(r.d, w);
	const f32 denom = uu * dd - ud * ud;
	f32 s = 0.0F;    // along the segment
	// w points from the segment to the ray origin, so both of these are positive when the closest
	// point lies towards b. they had the opposite sign, which clamped s to 0 and made every line
	// and arrow handle grabbable only at its tail
	if (denom > 1e-8F * uu * dd) {
		s = std::clamp((dd * uw - ud * dw) / denom, 0.0F, 1.0F);
	} else if (uu > 0.0F) {
		s = std::clamp(uw / uu, 0.0F, 1.0F);
	}
	const glm::vec3 on_segment = a + u * s;
	const f32 t = glm::dot(on_segment - r.o, r.d) / dd;
	if (t < 0.0F) {
		return std::nullopt;
	}
	return glm::distance(r.o + r.d * t, on_segment) <= thickness ? Hit(t) : std::nullopt;
}

auto sphereHit(const LocalRay& r, glm::vec3 center, f32 radius) -> Hit {
	const f32 t = glm::dot(center - r.o, r.d) / glm::dot(r.d, r.d);
	if (t < 0.0F) {
		return std::nullopt;
	}
	return glm::distance(r.o + r.d * t, center) <= radius ? Hit(t) : std::nullopt;
}

auto boxHit(const LocalRay& r, glm::vec3 center, glm::vec3 half) -> Hit {
	f32 near_t = 0.0F;
	f32 far_t = 1e30F;
	for (i32 i = 0; i < 3; ++i) {
		const f32 origin = r.o[i] - center[i];
		if (std::abs(r.d[i]) < 1e-9F) {
			if (std::abs(origin) > half[i]) {
				return std::nullopt;
			}
			continue;
		}
		f32 t0 = (-half[i] - origin) / r.d[i];
		f32 t1 = (half[i] - origin) / r.d[i];
		if (t0 > t1) {
			std::swap(t0, t1);
		}
		near_t = std::max(near_t, t0);
		far_t = std::min(far_t, t1);
		if (near_t > far_t) {
			return std::nullopt;
		}
	}
	return near_t;
}

auto planeParam(const LocalRay& r, glm::vec3 point, glm::vec3 normal) -> Hit {
	const f32 denom = glm::dot(r.d, normal);
	if (std::abs(denom) < 1e-7F) {
		return std::nullopt;
	}
	const f32 t = glm::dot(point - r.o, normal) / denom;
	return t >= 0.0F ? Hit(t) : std::nullopt;
}

auto hitPrimitive(const LocalRay& r, const Primitive& p, f32 thickness) -> Hit {
	switch (p.kind) {
		case Primitive::Kind::line:
		case Primitive::Kind::arrow: return segmentHit(r, p.a, p.b, thickness);
		case Primitive::Kind::cone: return segmentHit(r, p.a, p.a + p.b, thickness);
		case Primitive::Kind::sphere: return sphereHit(r, p.a, std::max(p.size, thickness));
		case Primitive::Kind::box: return boxHit(r, p.a, p.b + glm::vec3(thickness));
		case Primitive::Kind::ring: {
			const glm::vec3 normal = glm::normalize(p.b);
			const Hit t = planeParam(r, p.a, normal);
			if (!t) {
				return std::nullopt;
			}
			return std::abs(glm::distance(r.o + r.d * *t, p.a) - p.size) <= thickness ? t : std::nullopt;
		}
		case Primitive::Kind::quad: {
			// the plane is the axis the extents are flat on
			i32 flat = 0;
			for (i32 i = 1; i < 3; ++i) {
				if (std::abs(p.b[i]) < std::abs(p.b[flat])) {
					flat = i;
				}
			}
			glm::vec3 normal(0.0F);
			normal[flat] = 1.0F;
			const Hit t = planeParam(r, p.a, normal);
			if (!t) {
				return std::nullopt;
			}
			const glm::vec3 local = r.o + r.d * *t - p.a;
			for (i32 i = 0; i < 3; ++i) {
				if (i != flat && std::abs(local[i]) > std::abs(p.b[i]) + thickness) {
					return std::nullopt;
				}
			}
			return t;
		}
		case Primitive::Kind::mesh: return std::nullopt;
	}
	return std::nullopt;
}

auto basisOf(glm::vec3 n) -> std::pair<glm::vec3, glm::vec3> {
	n = glm::normalize(n);
	const glm::vec3 helper = std::abs(n.x) < 0.9F ? glm::vec3(1.0F, 0.0F, 0.0F) : glm::vec3(0.0F, 1.0F, 0.0F);
	const glm::vec3 u = glm::normalize(glm::cross(n, helper));
	return {u, glm::cross(n, u)};
}

auto dragValue(const LocalRay& r, const Handle& handle, glm::vec3 camera_forward, glm::vec2 pixel, f32& angle)
    -> std::optional<glm::vec3> {
	switch (handle.constraint) {
		case Constraint::axis: {
			const glm::vec3 u = glm::normalize(handle.axis);
			const glm::vec3 w = r.o;
			const f32 ud = glm::dot(u, r.d);
			const f32 dd = glm::dot(r.d, r.d);
			const f32 denom = dd - ud * ud;
			if (denom < 1e-9F * dd) {
				return std::nullopt;
			}
			// same closest-point parameter as segmentHit, so the same sign: positive towards +axis
			const f32 s = (dd * glm::dot(u, w) - ud * glm::dot(r.d, w)) / denom;
			return u * s;
		}
		case Constraint::plane:
		case Constraint::free: {
			const glm::vec3 normal = handle.constraint == Constraint::plane ? glm::normalize(handle.axis) : camera_forward;
			const Hit t = planeParam(r, glm::vec3(0.0F), normal);
			if (!t) {
				return std::nullopt;
			}
			return r.o + r.d * *t;
		}
		case Constraint::ring: {
			const glm::vec3 normal = glm::normalize(handle.axis);
			const Hit t = planeParam(r, glm::vec3(0.0F), normal);
			if (!t) {
				return std::nullopt;
			}
			const auto [u, v] = basisOf(normal);
			const glm::vec3 p = r.o + r.d * *t;
			angle = std::atan2(glm::dot(p, v), glm::dot(p, u));
			return glm::vec3(angle, 0.0F, 0.0F);
		}
		case Constraint::screen: return glm::vec3(pixel, 0.0F);
		case Constraint::none: return glm::vec3(0.0F);
	}
	return std::nullopt;
}

auto wrapAngle(f32 radians) -> f32 {
	while (radians > glm::pi<f32>()) {
		radians -= glm::two_pi<f32>();
	}
	while (radians < -glm::pi<f32>()) {
		radians += glm::two_pi<f32>();
	}
	return radians;
}

auto snapped(f32 value, f32 step) -> f32 {
	return step > 0.0F ? std::round(value / step) * step : value;
}

void drawHandle(const Handle& handle, const glm::mat4& m, glm::vec4 color, const toast::debug::Style& style) {
	const auto point = [&](glm::vec3 p) { return glm::vec3(m * glm::vec4(p, 1.0F)); };
	const auto direction = [&](glm::vec3 d) { return glm::vec3(m * glm::vec4(d, 0.0F)); };
	const f32 scale = glm::length(glm::vec3(m[0]));
	for (const auto& p : handle.geometry) {
		switch (p.kind) {
			case Primitive::Kind::line: toast::debug::line(point(p.a), point(p.b), color, style); break;
			case Primitive::Kind::arrow: toast::debug::arrow(point(p.a), point(p.b), color, p.size * scale, style); break;
			case Primitive::Kind::box: {
				glm::mat4 t = m * glm::translate(glm::mat4(1.0F), p.a) * glm::scale(glm::mat4(1.0F), p.b * 2.0F);
				toast::debug::box(t, color, style);
				break;
			}
			case Primitive::Kind::sphere: toast::debug::sphere(point(p.a), p.size * scale, color, style); break;
			case Primitive::Kind::ring: {
				const auto [u, v] = basisOf(p.b);
				glm::vec3 previous = point(p.a + u * p.size);
				for (i32 i = 1; i <= k_ring_segments; ++i) {
					const f32 angle = glm::two_pi<f32>() * static_cast<f32>(i) / static_cast<f32>(k_ring_segments);
					const glm::vec3 next = point(p.a + (u * std::cos(angle) + v * std::sin(angle)) * p.size);
					toast::debug::line(previous, next, color, style);
					previous = next;
				}
				break;
			}
			case Primitive::Kind::cone: {
				const glm::vec3 axis = direction(p.b);
				toast::debug::cone(point(p.a), glm::normalize(axis), glm::length(axis), p.size, color, style);
				break;
			}
			case Primitive::Kind::quad: {
				i32 flat = 0;
				for (i32 i = 1; i < 3; ++i) {
					if (std::abs(p.b[i]) < std::abs(p.b[flat])) {
						flat = i;
					}
				}
				const i32 first = (flat + 1) % 3;
				const i32 second = (flat + 2) % 3;
				glm::vec3 u(0.0F);
				glm::vec3 v(0.0F);
				u[first] = p.b[first];
				v[second] = p.b[second];
				const glm::vec3 corners[4] = {point(p.a - u - v), point(p.a + u - v), point(p.a + u + v), point(p.a - u + v)};
				for (i32 i = 0; i < 4; ++i) {
					toast::debug::line(corners[i], corners[(i + 1) % 4], color, style);
				}
				break;
			}
			case Primitive::Kind::mesh: toast::debug::mesh(p.mesh, m * p.local, color, style); break;
		}
	}
}

}

void GizmoService::setPointer(const toast::gizmo::Pointer& pointer) {
	m_pointer = pointer;
	const bool down = pointer.valid && pointer.down;
	m_pressed = down && !m_previous_down;
	m_released = !down && m_previous_down;
	m_previous_down = down;
	++m_frame;
	m_hovering = m_next_hovering;
	m_dragging = m_next_dragging;
	m_next_hovering = false;
	m_next_dragging = false;

	std::erase_if(m_states, [&](const auto& entry) {
		return m_frame - entry.second.frame > k_forget_after_frames || (!pointer.valid && entry.second.active >= 0);
	});
}

auto GizmoService::active() const -> bool {
	return m_pointer.valid;
}

auto GizmoService::capturing() const -> bool {
	return m_pointer.valid && (m_hovering || m_dragging);
}

void GizmoService::outline(toast::UID node, glm::vec4 color) {
	m_outlines.emplace_back(node, color);
}

auto GizmoService::takeOutlines() -> std::vector<std::pair<toast::UID, glm::vec4>> {
	return std::exchange(m_outlines, {});
}

auto GizmoService::custom(u64 id, const Shape& shape) -> Result {
	State& state = m_states[id];
	if (state.frame == m_frame) {
		return state.result;
	}
	state.frame = m_frame;
	state.result = {};

	const auto view = currentView();
	if (!view || shape.handles.empty()) {
		return state.result;
	}

	glm::mat4 base = shape.transform;
	const glm::vec3 origin_world = glm::vec3(base[3]);
	const f32 distance = std::max(glm::distance(view->position, origin_world), 0.001F);
	f32 scale = 1.0F;
	if (shape.screen_size > 0.0F) {
		for (i32 i = 0; i < 3; ++i) {
			base[i] = glm::vec4(glm::normalize(glm::vec3(base[i])), 0.0F);    // the size of the node does not size its gizmo
		}
		scale = shape.screen_size * view->pixel_at_one * distance;
	}
	const glm::mat4 m = base * glm::scale(glm::mat4(1.0F), glm::vec3(scale));
	// a drag is measured in the frame it started in. callers usually put the gizmo on the value
	// they're dragging (a path point, a light), so the current frame moves with every applied
	// delta and measuring in it fed each frame's change back into the next
	const glm::mat4 inverse = state.active >= 0 ? state.drag_inverse : glm::inverse(m);
	const f32 thickness = k_pick_pixels * view->pixel_at_one * distance / scale;

	LocalRay ray {};
	glm::vec2 pixel = m_pointer.position;
	if (m_pointer.valid) {
		const auto world = view->camera->screenPointToRay(m_pointer.position, view->size);
		ray.o = glm::vec3(inverse * glm::vec4(world.origin, 1.0F));
		ray.d = glm::vec3(inverse * glm::vec4(world.direction, 0.0F));
	}
	const glm::vec3 local_forward = glm::normalize(glm::vec3(inverse * glm::vec4(view->forward, 0.0F)));

	// who is under the pointer
	i32 hovered = -1;
	f32 nearest = 1e30F;
	if (m_pointer.valid && state.active < 0) {
		for (usize i = 0; i < shape.handles.size(); ++i) {
			for (const auto& primitive : shape.handles[i].geometry) {
				if (const Hit t = hitPrimitive(ray, primitive, thickness); t && *t < nearest) {
					nearest = *t;
					hovered = static_cast<i32>(i);
				}
			}
		}
		if (m_dragging) {
			hovered = -1;
		}
	}

	Result& result = state.result;
	const auto reset_drag = [&] { state.active = -1; };

	if (state.active < 0 && hovered >= 0 && m_pressed) {
		state.active = hovered;
		state.moved = false;
		state.start_pixel = pixel;
		state.previous_pixel = pixel;
		f32 angle = 0.0F;
		const auto value = dragValue(ray, shape.handles[hovered], local_forward, pixel, angle);
		state.origin = value.value_or(glm::vec3(0.0F));
		state.drag_inverse = inverse;
		state.drag_scale = scale;
		state.previous = glm::vec3(0.0F);
		state.start_angle = angle;
		state.previous_angle = 0.0F;
		result.started = true;
	}

	if (state.active >= 0) {
		const Handle& handle = shape.handles[std::min<usize>(static_cast<usize>(state.active), shape.handles.size() - 1)];
		if (glm::distance(pixel, state.start_pixel) > k_click_pixels) {
			state.moved = true;
		}
		if (m_released || !m_pointer.valid) {
			result.released = true;
			result.clicked = !state.moved;
			result.active = state.active;
			result.total = state.previous;
			result.angle = state.previous_angle;
			reset_drag();
		} else {
			result.dragging = handle.constraint != Constraint::none;
			result.active = state.active;
			f32 angle = 0.0F;
			if (const auto value = dragValue(ray, handle, local_forward, pixel, angle)) {
				if (handle.constraint == Constraint::ring) {
					const f32 step = wrapAngle(angle - state.start_angle - glm::radians(state.previous_angle));
					const f32 total_degrees = state.previous_angle + glm::degrees(step);
					const f32 snapped_degrees = snapped(total_degrees, handle.snap);
					const f32 change = snapped_degrees - state.previous_angle;
					const glm::vec3 axis = glm::normalize(handle.axis);
					result.rotation = glm::angleAxis(glm::radians(change), axis);
					result.angle = snapped_degrees;
					result.total = axis * snapped_degrees;
					result.delta = axis * change;
					state.previous_angle = snapped_degrees;
					state.previous = result.total;
				} else {
					glm::vec3 total = (*value - state.origin) * (handle.constraint == Constraint::screen ? 1.0F : state.drag_scale);
					for (i32 i = 0; i < 3; ++i) {
						total[i] = snapped(total[i], handle.snap);
					}
					result.delta = total - state.previous;
					result.total = total;
					state.previous = total;
				}
			}
			state.previous_pixel = pixel;
		}
	}

	if (state.active >= 0) {
		m_next_dragging = true;
	}
	result.hovered = state.active >= 0 ? state.active : hovered;
	if (hovered >= 0 || state.active >= 0) {
		m_next_hovering = true;
	}

	// draw
	if (toast::debug::enabled()) {
		const toast::debug::Style style {.depth_test = !shape.always_on_top};
		for (usize i = 0; i < shape.handles.size(); ++i) {
			const Handle& handle = shape.handles[i];
			const bool is_active = state.active == static_cast<i32>(i);
			const bool is_hovered = state.active < 0 && hovered == static_cast<i32>(i);
			drawHandle(handle, m, is_active ? handle.active_color : is_hovered ? handle.hover_color : handle.color, style);
		}
	}
	return result;
}

auto GizmoService::icon(u64 id, glm::vec3 position, toast::UID texture, glm::vec4 tint) -> bool {
	State& state = m_states[id];
	if (state.frame == m_frame) {
		return state.result.clicked;
	}
	state.frame = m_frame;
	state.result = {};

	const auto view = currentView();
	if (!view) {
		return false;
	}
	const f32 distance = std::max(glm::distance(view->position, position), 0.001F);
	const f32 size = k_icon_pixels * view->pixel_at_one * distance;

	bool hovered = false;
	if (m_pointer.valid && !m_dragging) {
		const auto ray = view->camera->screenPointToRay(m_pointer.position, view->size);
		hovered = sphereHit({ray.origin, ray.direction}, position, size * 0.5F).has_value();
	}
	if (hovered && m_pressed) {
		state.active = 0;
		state.moved = false;
		state.start_pixel = m_pointer.position;
	}
	if (state.active >= 0) {
		if (glm::distance(m_pointer.position, state.start_pixel) > k_click_pixels) {
			state.moved = true;
		}
		if (m_released || !m_pointer.valid) {
			state.result.clicked = !state.moved && hovered;
			state.active = -1;
		} else {
			m_next_dragging = true;
		}
	}
	if (hovered || state.active >= 0) {
		m_next_hovering = true;
	}

	toast::debug::billboard(
	    position,
	    size,
	    texture,
	    hovered || state.active >= 0 ? glm::vec4(glm::vec3(tint) * 1.3F, tint.a) : tint,
	    {.depth_test = false}
	);
	return state.result.clicked;
}

}
