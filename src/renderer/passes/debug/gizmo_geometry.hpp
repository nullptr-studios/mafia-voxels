/**
 * @file gizmo_geometry.hpp
 * @author Xein
 * @date 21 Dec 2026
 *
 * @brief Turns the editor's gizmo draw list into the vertices and label boxes the gizmo pass draws.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <editor/gizmo_draw_list.hpp>
#include <glm/glm.hpp>
#include <optional>
#include <utility>
#include <vector>

namespace renderer::gizmo_geometry {

/// Label padding around the text, in pixels.
inline constexpr glm::vec2 k_label_padding {8.0f, 4.0f};

/**
 * @brief One corner of a line's screen-space quad. Matches `LineInput` in gizmo.slang.
 *
 * Every corner carries both ends; the vertex shader projects them and pushes
 * the corner out sideways by the width in pixels.
 */
struct LineVertex {
	glm::vec3 a {0.0f};         ///< Line start, world space.
	glm::vec3 b {0.0f};         ///< Line end, world space.
	glm::vec4 color {1.0f};     ///< RGBA.
	glm::vec4 params {0.0f};    ///< x end (0 start, 1 end), y side (-1 or 1), z width in pixels, w 1 when dotted.
};

/**
 * @brief One corner of a flat shaded triangle. Matches `TriangleInput` in gizmo.slang.
 */
struct TriangleVertex {
	glm::vec3 position {0.0f};    ///< World space.
	glm::vec3 normal {0.0f};      ///< The triangle's normal.
	glm::vec4 color {1.0f};       ///< RGBA.
};

/**
 * @brief Where a label's background and text go, in output pixels, +Y down.
 */
struct LabelBox {
	glm::vec2 min {0.0f};     ///< Top left of the background.
	glm::vec2 max {0.0f};     ///< Bottom right of the background.
	glm::vec2 text {0.0f};    ///< Top left of the text.
};

/**
 * @brief Expands each line into the six corners of two triangles.
 *
 * Lines thinner than zero pixels or with a non-finite end are skipped.
 *
 * @param lines  The editor's lines.
 * @param out    Cleared, then filled with six vertices per drawn line.
 */
inline void buildLines(const std::vector<editor::GizmoLine>& lines, std::vector<LineVertex>& out) {
	// (end, side) of the two triangles of the quad
	constexpr std::array<glm::vec2, 6> k_corners {
	  glm::vec2 {0.0f, -1.0f},
	  glm::vec2 {1.0f, -1.0f},
	  glm::vec2 {1.0f,  1.0f},
	  glm::vec2 {0.0f, -1.0f},
	  glm::vec2 {1.0f,  1.0f},
	  glm::vec2 {0.0f,  1.0f},
	};
	out.clear();
	out.reserve(lines.size() * k_corners.size());
	for (const editor::GizmoLine& line : lines) {
		const bool finite = !glm::any(glm::isnan(line.a)) && !glm::any(glm::isinf(line.a)) && !glm::any(glm::isnan(line.b)) &&
		                    !glm::any(glm::isinf(line.b));
		if (!finite || !(line.width_px > 0.0f)) {
			continue;
		}
		for (const glm::vec2& corner : k_corners) {
			out.push_back({
			  .a = line.a,
			  .b = line.b,
			  .color = line.color,
			  .params = {corner.x, corner.y, line.width_px, line.dotted ? 1.0f : 0.0f},
			});
		}
	}
}

/**
 * @brief Lists the triangles' corners, farthest triangle first.
 *
 * The pass writes no depth, so back to front is what keeps a solid's far
 * faces under its near ones.
 *
 * @param triangles     The editor's triangles.
 * @param eye           Camera position, world space.
 * @param forward       Camera forward, world space, unit length.
 * @param orthographic  True to sort along @p forward rather than by distance from @p eye.
 * @param out           Cleared, then filled with three vertices per triangle.
 * @param order         Scratch for the sort, reused across calls so a steady gizmo allocates nothing.
 */
inline void buildTriangles(
    const std::vector<editor::GizmoTriangle>& triangles, const glm::vec3& eye, const glm::vec3& forward, bool orthographic,
    std::vector<TriangleVertex>& out, std::vector<std::pair<float, size_t>>& order
) {
	order.clear();
	order.reserve(triangles.size());
	for (size_t i = 0; i < triangles.size(); ++i) {
		const editor::GizmoTriangle& t = triangles[i];
		const glm::vec3 centre = (t.a + t.b + t.c) / 3.0f;
		const float depth = orthographic ? glm::dot(centre - eye, forward) : glm::dot(centre - eye, centre - eye);
		order.emplace_back(depth, i);
	}
	std::stable_sort(order.begin(), order.end(), [](const auto& l, const auto& r) { return l.first > r.first; });

	out.clear();
	out.reserve(triangles.size() * 3);
	for (const auto& [depth, index] : order) {
		const editor::GizmoTriangle& t = triangles[index];
		out.push_back({.position = t.a, .normal = t.normal, .color = t.color});
		out.push_back({.position = t.b, .normal = t.normal, .color = t.color});
		out.push_back({.position = t.c, .normal = t.normal, .color = t.color});
	}
}

/**
 * @brief Places a label on screen.
 *
 * The anchor is projected, then moved by `offset_px`; that point is the top
 * left corner of the background, which pads the text by k_label_padding.
 *
 * @param view_projection  The frame's view-projection (Y already flipped, as the renderer builds it).
 * @param extent           Output size in pixels.
 * @param label            The label.
 * @param text_size        The text's size in pixels.
 * @return The box, or nothing when the anchor is behind the camera.
 */
[[nodiscard]]
inline auto labelBox(
    const glm::mat4& view_projection, const glm::vec2& extent, const editor::GizmoLabel& label, const glm::vec2& text_size
) -> std::optional<LabelBox> {
	const glm::vec4 clip = view_projection * glm::vec4(label.anchor, 1.0f);
	if (!(clip.w > 1e-6f)) {
		return std::nullopt;
	}
	const glm::vec2 ndc = glm::vec2(clip) / clip.w;
	const glm::vec2 pixel = ((ndc * 0.5f) + 0.5f) * extent;
	LabelBox box;
	box.min = pixel + label.offset_px;
	box.text = box.min + k_label_padding;
	box.max = box.text + text_size + k_label_padding;
	return box;
}

}
