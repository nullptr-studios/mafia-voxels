/**
 * @file light_gizmo.hpp
 * @author dario
 * @date 29/10/2026
 */

#pragma once

#include "light.hpp"
#include "renderer/fwd.hpp"
#include "renderer/render_frame.hpp"

#include <array>
#include <glm/glm.hpp>
#include <utility>

namespace renderer::light_gizmo {

constexpr size_t k_max_handles = 6;

struct Handle {
	GizmoHandle handle = GizmoHandle::none;
	glm::vec3 local {0.0f};
};

[[nodiscard]]
auto handles(const Light& light) -> std::pair<std::array<Handle, k_max_handles>, uint32_t>;

[[nodiscard]]
auto handleDistance(const Light& light, GizmoHandle handle) -> float;

void applyHandleDistance(Light& light, GizmoHandle handle, float distance);

[[nodiscard]]
auto handleField(const Light& light, GizmoHandle handle) -> const char*;

void draw(const Light& light);

}
