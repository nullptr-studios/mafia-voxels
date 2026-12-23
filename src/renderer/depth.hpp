/**
 * @file depth.hpp
 * @author dario
 * @date 09/10/2026
 * @api VOXEL_API
 */

#pragma once

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/glm.hpp>
#include <vulkan/vulkan.hpp>

namespace renderer::depth {

inline constexpr bool k_reversed_z = true;

inline constexpr float k_near = k_reversed_z ? 1.0f : 0.0f;
inline constexpr float k_far = k_reversed_z ? 0.0f : 1.0f;

inline constexpr float k_clear = k_far;

inline constexpr vk::CompareOp k_closer = k_reversed_z ? vk::CompareOp::eGreater : vk::CompareOp::eLess;
inline constexpr vk::CompareOp k_closer_or_equal = k_reversed_z ? vk::CompareOp::eGreaterOrEqual : vk::CompareOp::eLessOrEqual;

[[nodiscard]]
inline auto perspective(float fovy, float aspect, float near_plane, float far_plane) -> glm::mat4 {
	return k_reversed_z ? glm::perspectiveRH_ZO(fovy, aspect, far_plane, near_plane)
	                    : glm::perspectiveRH_ZO(fovy, aspect, near_plane, far_plane);
}

/**
 * @brief Returns the near plane an orthographic camera really uses, as a signed distance along its forward.
 *
 * A parallel projection has no eye, so clipping a near_plane in front of the
 * camera position would slice through whatever the camera sits in. An
 * orthographic camera clips half its far distance *behind* its position
 * instead; Camera::getProjection() passes this to orthographic(). It matches
 * `editor::orthographicNear()` in the editor's camera_view.hpp, so picking and
 * drawing agree.
 *
 * Shaders don't need it: primaryRayOrigin() in lighting.slang starts rays at
 * the camera plane, or just in front of a surface behind it.
 *
 * @param far_plane  The camera's far clip distance in metres.
 * @return `-far_plane / 2`: negative, behind the camera position.
 */
[[nodiscard]]
constexpr auto orthographicNear(float far_plane) -> float {
	return -0.5f * far_plane;
}

/**
 * @brief Builds an orthographic projection with the renderer's depth convention.
 *
 * Honours k_reversed_z the same way perspective() does: with reversed-Z the near
 * plane maps to depth 1 and the far plane to depth 0. Zero-to-one depth. Like
 * perspective(), it does not flip Y: the caller does that (see Camera::getProjection()).
 *
 * @param width       Visible width in metres.
 * @param height      Visible height in metres.
 * @param near_plane  Near clip distance in metres; negative clips behind the camera position, see orthographicNear().
 * @param far_plane   Far clip distance in metres.
 * @return Projection matrix, centred on the view axis.
 */
[[nodiscard]]
inline auto orthographic(float width, float height, float near_plane, float far_plane) -> glm::mat4 {
	const float half_width = width * 0.5f;
	const float half_height = height * 0.5f;
	return k_reversed_z ? glm::orthoRH_ZO(-half_width, half_width, -half_height, half_height, far_plane, near_plane)
	                    : glm::orthoRH_ZO(-half_width, half_width, -half_height, half_height, near_plane, far_plane);
}

}
