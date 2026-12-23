/**
 * @file workspace_voxel.cpp
 * @author Xein
 * @date 15 Dec 2026
 */

#include "voxel/editor/voxel_editor_events.hpp"
#include "voxel/editor/voxel_tool.hpp"

#include <algorithm>
#include <toast/assets/assets.hpp>
#include <toast/assets/prefab.hpp>
#include <toast/log.hpp>
#include <toast/world/node_3d.hpp>
#include <unordered_set>
#include <voxel/assets/voxel_model.hpp>
#include <voxel/assets/voxel_palette.hpp>
#include <voxel/editor_overlays.hpp>
#include <voxel/nodes/carve_volume.hpp>
#include <voxel/nodes/fill_volume.hpp>
#include <voxel/nodes/paint_volume.hpp>
#include <voxel/nodes/procedural_voxel.hpp>
#include <voxel/nodes/voxel_bucket.hpp>
#include <voxel/nodes/voxel_group.hpp>
#include <voxel/nodes/voxel_line.hpp>
#include <voxel/nodes/voxel_mesh.hpp>
#include <voxel/nodes/voxel_node.hpp>
#include <voxel/nodes/voxel_piece.hpp>
#include <voxel/nodes/voxel_volume.hpp>
#include <voxel/runtime_pool.hpp>
#include <voxel/voxel_constants.hpp>

namespace voxel {

using editor::HistoryOperation;
using editor::IWorkspace;
using toast::Box;
using toast::Node;
using toast::UID;
using Phase = VoxelTool::State::Phase;

namespace {

[[nodiscard]]
auto voxelHistory(HistoryOperation operation, const Box<Node>& node, std::string subject) -> editor::HistoryEntry {
	editor::HistoryEntry context;
	context.operation = operation;
	if (node.exists()) {
		context.node = node->uid();
		context.node_name = node->name();
	}
	context.subject = std::move(subject);
	return context;
}

[[nodiscard]]
auto voxelPieceOf(const Box<Node>& node) -> VoxelPiece* {
	return node.exists() ? reflect_cast<VoxelPiece>(&const_cast<Node&>(*node)) : nullptr;
}

[[nodiscard]]
auto parentOf(Box<Node> node) -> Box<Node> {
	return node.exists() ? node->parent() : Box<Node> {};
}

[[nodiscard]]
auto indexOf(const Box<Node>& parent, const Box<Node>& child) -> usize {
	const auto& siblings = parent->children();
	return static_cast<usize>(std::ranges::find(siblings, child) - siblings.begin());
}

[[nodiscard]]
auto voxelFloorHalf(int32_t value) noexcept -> int32_t {
	return value >= 0 ? value / 2 : -((-value + 1) / 2);
}

[[nodiscard]]
auto voxelQuarterTurn(uint32_t axis, int32_t turns) -> glm::mat3 {
	glm::mat3 out(1.0f);
	const int32_t steps = ((turns % 4) + 4) % 4;
	const int a = static_cast<int>((axis + 1) % 3);
	const int b = static_cast<int>((axis + 2) % 3);
	for (int32_t i = 0; i < steps; ++i) {
		glm::mat3 quarter(1.0f);
		quarter[a][a] = 0.0f;
		quarter[b][b] = 0.0f;
		quarter[a][b] = 1.0f;
		quarter[b][a] = -1.0f;
		out = quarter * out;
	}
	return out;
}

constexpr std::array<std::string_view, 4> k_volume_types {
  "voxel::FillVolume", "voxel::CarveVolume", "voxel::PaintVolume", "voxel::VoxelLine"
};

enum : uint8_t {
	k_tool_select = 0,
	k_tool_move = 1,
	k_tool_extrude = 2,
	k_tool_buildup = 3,
	k_tool_carve = 4,
	k_tool_paint = 5,
	k_tool_bucket = 6,
	k_tool_split = 7,
	k_tool_slice = 8,
	k_tool_line = 9,
};

constexpr uint32_t k_left_button = 1;
constexpr int k_shift_mod = 0x0001;
constexpr int k_escape_key = 27;
constexpr int k_tab_key = 9;

[[nodiscard]]
auto boxToolKind(uint32_t tool) noexcept -> uint8_t {
	if (tool == k_tool_carve) {
		return 1;
	}
	if (tool == k_tool_paint) {
		return 2;
	}
	return 0;
}

[[nodiscard]]
auto boxToolNodeType(uint32_t tool) noexcept -> const char* {
	if (tool == k_tool_carve) {
		return "voxel::CarveVolume";
	}
	if (tool == k_tool_paint) {
		return "voxel::PaintVolume";
	}
	if (tool == k_tool_line) {
		return "voxel::VoxelLine";
	}
	return "voxel::FillVolume";
}

[[nodiscard]]
auto boxToolColor(uint32_t tool) noexcept -> glm::vec4 {
	if (tool == k_tool_carve) {
		return {1.0f, 0.35f, 0.2f, 1.0f};
	}
	if (tool == k_tool_paint) {
		return {0.2f, 0.6f, 1.0f, 1.0f};
	}
	return {0.3f, 1.0f, 0.4f, 1.0f};
}

struct ShapeRay {
	glm::vec3 origin;
	glm::vec3 direction;
};

[[nodiscard]]
auto voxelShapeRay(ProceduralVoxel& shape, const editor::Ray& ray) -> ShapeRay {
	shape.syncTransform();
	const glm::mat4 to_shape = glm::inverse(shape.getWorldTransform());
	return {
	  glm::vec3(to_shape * glm::vec4(ray.origin, 1.0f)) / k_voxel_size,
	  glm::vec3(to_shape * glm::vec4(ray.direction, 0.0f)) / k_voxel_size
	};
}

[[nodiscard]]
auto voxelCellOnPlane(const ShapeRay& ray, int axis, float coordinate) -> std::optional<glm::ivec3> {
	if (std::abs(ray.direction[axis]) < 1e-6f) {
		return std::nullopt;
	}
	const float t = (coordinate - ray.origin[axis]) / ray.direction[axis];
	if (t < 0.0f) {
		return std::nullopt;
	}
	return glm::ivec3(glm::floor(ray.origin + ray.direction * t));
}

[[nodiscard]]
auto voxelShapeHit(ProceduralVoxel& shape, const ShapeRay& ray) -> std::optional<VolumeHit> {
	std::optional<VolumeHit> hit = shape.raycastVoxels(ray.origin, ray.direction, 1e6f);
	if (hit.has_value()) {
		if (hit->normal == glm::ivec3(0)) {
			hit->normal = -dominantAxis(ray.direction);
		}
	}
	return hit;
}

[[nodiscard]]
auto voxelSnapStep(float snap) -> int32_t {
	if (snap <= 0.0001f) {
		return 1;
	}
	return std::max<int32_t>(1, static_cast<int32_t>(std::lround(snap / k_voxel_size)));
}

struct BoxEntry {
	glm::vec3 point;
	int axis = 0;
	int32_t sign = 1;
};

[[nodiscard]]
auto voxelRayBox(const glm::vec3& origin, const glm::vec3& direction, glm::vec3 lo, glm::vec3 hi) -> std::optional<BoxEntry> {
	float t_enter = -std::numeric_limits<float>::max();
	float t_exit = std::numeric_limits<float>::max();
	int axis = -1;
	for (int a = 0; a < 3; ++a) {
		if (std::abs(direction[a]) < 1e-9f) {
			if (origin[a] < lo[a] || origin[a] > hi[a]) {
				return std::nullopt;
			}
			continue;
		}
		float t0 = (lo[a] - origin[a]) / direction[a];
		float t1 = (hi[a] - origin[a]) / direction[a];
		if (t0 > t1) {
			std::swap(t0, t1);
		}
		if (t0 > t_enter) {
			t_enter = t0;
			axis = a;
		}
		t_exit = std::min(t_exit, t1);
	}
	if (axis < 0 || t_enter > t_exit || t_exit < 0.0f || t_enter < 0.0f) {
		return std::nullopt;
	}
	return BoxEntry {origin + direction * t_enter, axis, direction[axis] > 0.0f ? -1 : 1};
}

void resetOverlays() {
	EditorOverlays& overlays = editorOverlays();
	overlays.tool_box_active = false;
	overlays.tool_box2_active = false;
	overlays.tool_piece = nullptr;
	overlays.cut_active = false;
}

}

VoxelTool::VoxelTool(editor::IWorkspaceHost& host) : m_host(host) {
	subscribe();
}

VoxelTool::~VoxelTool() {
	resetOverlays();
}

void VoxelTool::release() {
	// previews are nodes of this extension so they go before its code does
	for (auto& [handle, tool] : m_states) {
		if (IWorkspace* workspace = m_host.find(handle); workspace != nullptr && tool.preview.exists()) {
			workspace->destroyTree(tool.preview);
		}
	}
	m_states.clear();
}

auto VoxelTool::state(IWorkspace& workspace) -> State& {
	return m_states[workspace.handle()];
}

auto VoxelTool::toolShape(IWorkspace& workspace) -> ProceduralVoxel* {
	Box<Node> focused = workspace.focused();
	if (focused.exists()) {
		if (auto* shape = reflect_cast<ProceduralVoxel>(&*focused)) {
			return shape;
		}
		if (auto* owner = owningProceduralVoxel(*focused)) {
			return owner;
		}
	}
	Box<Node> root = workspace.root();
	return root.exists() ? reflect_cast<ProceduralVoxel>(&*root) : nullptr;
}

auto VoxelTool::State::box() const -> std::pair<glm::ivec3, glm::ivec3> {
	if (tool == k_tool_line) {
		const int along = lineAxisFor(anchor, current) == LineAxis::y ? 1 : 0;
		const int across = 1 - along;
		const glm::ivec3 tile = along == 1 ? glm::ivec3(line_tile.y, line_tile.x, line_tile.z) : line_tile;
		const auto floor_to = [this](int32_t v) {
			return snap_plane > 1 ? static_cast<int32_t>(std::floor(static_cast<double>(v) / snap_plane)) * snap_plane : v;
		};
		const auto ceil_to = [this, &floor_to](int32_t v) { return snap_plane > 1 ? floor_to(v) + snap_plane - 1 : v; };
		glm::ivec3 first = anchor;
		first[across] = floor_to(anchor[across]);
		glm::ivec3 last = first + tile - 1;
		const int32_t low = floor_to(std::min(anchor[along], current[along]));
		first[along] = low;
		last[along] = anchor[along] == current[along] ? low + tile[along] - 1 : ceil_to(std::max(anchor[along], current[along]));
		return {first, last};
	}
	glm::ivec3 min = glm::min(anchor, current);
	glm::ivec3 max = glm::max(anchor, current);
	if (snap_plane > 1) {
		for (int a = 0; a < 3; ++a) {
			if (a == axis) {
				continue;
			}
			min[a] = static_cast<int32_t>(std::floor(static_cast<double>(min[a]) / snap_plane)) * snap_plane;
			max[a] = ((static_cast<int32_t>(std::floor(static_cast<double>(max[a]) / snap_plane)) + 1) * snap_plane) - 1;
		}
	}
	const int32_t first = depth > 0 ? surface + sign : surface;
	const int32_t last = depth > 0 ? first + (sign * (depth - 1)) : first - (sign * (-depth - 1));
	min[axis] = std::min(first, last);
	max[axis] = std::max(first, last);
	return {min, max};
}

auto VoxelTool::wrapInGroup(IWorkspace& workspace, Box<Node> node, std::string_view name) -> Box<Node> {
	Box<Node> parent = parentOf(node);
	const usize index = indexOf(parent, node);
	Box<Node> group = workspace.createNode(parent, "voxel::VoxelGroup");
	group->name(workspace.uniqueChildName(*parent, name));
	workspace.reparent(group, parent, index);
	workspace.reparent(node, group, 0);
	return group;
}

auto VoxelTool::hovering(IWorkspace& workspace) -> bool {
	const State& tool = state(workspace);
	return tool.phase != Phase::idle || tool.tool == k_tool_extrude;
}

auto VoxelTool::busy(IWorkspace& workspace) -> bool {
	return state(workspace).phase != Phase::idle;
}

auto VoxelTool::picksNodes(IWorkspace& workspace) -> bool {
	Box<Node> root = workspace.root();
	return !root.exists() || reflect_cast<ProceduralVoxel>(&*root) == nullptr;
}

void VoxelTool::cancel(IWorkspace& workspace) {
	State& tool = state(workspace);
	tool.phase = Phase::idle;
	tool.dragging = false;
	resetOverlays();
}

void VoxelTool::closing(IWorkspace& workspace) {
	const auto found = m_states.find(workspace.handle());
	if (found == m_states.end()) {
		return;
	}
	if (found->second.preview.exists()) {
		workspace.destroyTree(found->second.preview);
	}
	m_states.erase(found);
}

void VoxelTool::tick(IWorkspace& workspace) {
	// another workspace took the engine so its grids should not show
	if (m_overlay_owner == 0 || workspace.handle() == m_overlay_owner) {
		return;
	}
	EditorOverlays& overlays = editorOverlays();
	overlays.surface_unit_grid = false;
	overlays.surface_voxel_grid = false;
	overlays.volume_edges = false;
	overlays.voxel_edges = false;
	m_overlay_owner = 0;
}

void VoxelTool::key(IWorkspace& workspace, int key, int action) {
	State& tool = state(workspace);
	if (key == k_escape_key && action == 1 && tool.phase != Phase::idle) {
		cancel(workspace);
	}
	if (key == k_tab_key && action == 1 && tool.phase == Phase::face) {
		tool.cut_axis = 1 - tool.cut_axis;
		mouseMove(workspace);
	}
}

void VoxelTool::updatePreview(IWorkspace& workspace, State& tool, uint8_t kind) {
	EditorOverlays& overlays = editorOverlays();
	const auto [min, max] = tool.box();
	overlays.tool_box_active = true;
	overlays.tool_box_min = min;
	overlays.tool_box_max = max;
	overlays.tool_box_kind = kind;
	if (kind > 2) {
		overlays.tool_piece = nullptr;
		return;
	}

	if (!tool.preview.exists()) {
		tool.preview = workspace.allocateNode("voxel::FillVolume");
	}
	auto* volume = tool.preview.exists() ? reflect_cast<VoxelVolume>(&*tool.preview) : nullptr;
	if (volume == nullptr) {
		overlays.tool_piece = nullptr;
		return;
	}

	const glm::ivec3 size = max - min + 1;
	if (volume->sizeVoxels() != size) {
		volume->setSizeVoxels(size);
	}
	int colour = tool.paint_id;
	if (tool.tool == k_tool_extrude) {
		if (auto* source = reflect_cast<VoxelVolume>(voxelPieceOf(workspace.find(tool.extrude_source)))) {
			colour = source->getId();
		}
	}
	volume->setId(colour);
	volume->setMode(kind == 0 ? static_cast<WriteMode>(tool.default_mode) : WriteMode::replace);
	const assets::Handle<assets::Script> script =
	    tool.default_script.data() != 0 ? assets::load<assets::Script>(tool.default_script)
			                                : assets::load<assets::Script>("core://Mafia Voxels/voxel_scripts/draw_box.lua");
	if (volume->scripts().empty() || volume->scripts().front().uid() != script.uid()) {
		volume->setShapeScript(script);
	}
	overlays.tool_piece = volume;
}

void VoxelTool::mouseMove(IWorkspace& workspace) {
	ProceduralVoxel* shape = toolShape(workspace);
	const std::optional<editor::Ray> ray = workspace.mouseRay(workspace.mouse());
	if (shape == nullptr || !ray.has_value()) {
		return;
	}
	EditorOverlays& overlays = editorOverlays();
	const ShapeRay local = voxelShapeRay(*shape, *ray);
	State& tool = state(workspace);

	if (tool.tool == k_tool_extrude && (tool.phase == Phase::idle || tool.phase == Phase::face)) {
		Box<Node> focused = workspace.focused();
		VoxelPiece* piece = focused.exists() ? reflect_cast<VoxelPiece>(&*focused) : nullptr;
		const EditBounds bounds = piece != nullptr ? pieceBounds(*piece) : EditBounds {};
		const std::optional<BoxEntry> entry =
		    piece != nullptr ? voxelRayBox(local.origin, local.direction, glm::vec3(bounds.min), glm::vec3(bounds.max + 1))
				                 : std::nullopt;
		if (!entry.has_value()) {
			cancel(workspace);
			return;
		}

		tool.phase = Phase::face;
		tool.snap_plane = 1;
		tool.snap_depth = voxelSnapStep(workspace.translateSnap());
		tool.extrude_source = piece->uid();
		tool.axis = entry->axis;
		tool.sign = entry->sign;
		tool.surface = entry->sign > 0 ? bounds.max[entry->axis] : bounds.min[entry->axis];
		tool.plane = static_cast<float>(entry->sign > 0 ? bounds.max[entry->axis] + 1 : bounds.min[entry->axis]);
		tool.face_min = bounds.min;
		tool.face_max = bounds.max;
		tool.depth = 1;

		const int cut = (tool.axis + 1 + tool.cut_axis) % 3;
		tool.cut_at = std::clamp(static_cast<int32_t>(std::lround(entry->point[cut])), bounds.min[cut], bounds.max[cut] + 1);

		overlays.tool_box_color = glm::vec4(1.0f, 0.639f, 0.0f, 1.0f);
		tool.anchor = bounds.min;
		tool.current = bounds.max;
		tool.current[cut] = tool.cut_at - 1;
		const bool lower = tool.cut_at > bounds.min[cut];
		const bool upper = tool.cut_at <= bounds.max[cut];
		if (!lower) {
			tool.current = bounds.max;
		}
		overlays.tool_root = shape->uid();
		updatePreview(workspace, tool, 3);
		overlays.tool_box2_active = lower && upper;
		if (overlays.tool_box2_active) {
			glm::ivec3 other_min = bounds.min;
			other_min[cut] = tool.cut_at;
			State other = tool;
			other.preview = {};
			other.anchor = other_min;
			other.current = bounds.max;
			std::tie(overlays.tool_box2_min, overlays.tool_box2_max) = other.box();
		}
		return;
	}

	if (tool.phase == Phase::part) {
		const int cut = (tool.axis + 1 + tool.cut_axis) % 3;
		const std::optional<glm::ivec3> cell = voxelCellOnPlane(local, tool.axis, tool.plane);
		const bool lower = tool.cut_at > tool.face_min[cut];
		const bool upper = tool.cut_at <= tool.face_max[cut];
		const bool pick_lower = lower && (!upper || (cell.has_value() && (*cell)[cut] < tool.cut_at));
		tool.anchor = tool.face_min;
		tool.current = tool.face_max;
		if (pick_lower) {
			tool.current[cut] = tool.cut_at - 1;
		} else {
			tool.anchor[cut] = tool.cut_at;
		}
		overlays.tool_box2_active = false;
		updatePreview(workspace, tool, 3);
		return;
	}

	if (tool.phase == Phase::box) {
		if (std::optional<glm::ivec3> cell = voxelCellOnPlane(local, tool.axis, tool.plane)) {
			tool.current = glm::clamp(*cell, tool.face_min, tool.face_max);
		}
	} else if (tool.phase == Phase::height) {
		const glm::ivec3 min = glm::min(tool.anchor, tool.current);
		const glm::ivec3 max = glm::max(tool.anchor, tool.current);
		glm::vec3 centre = (glm::vec3(min) + glm::vec3(max + 1)) * 0.5f;
		centre[tool.axis] = tool.plane;
		glm::vec3 line(0.0f);
		line[tool.axis] = static_cast<float>(tool.sign);

		const glm::vec3 w = centre - local.origin;
		const float b = glm::dot(line, local.direction);
		const float c = glm::dot(local.direction, local.direction);
		const float denominator = c - (b * b);
		if (std::abs(denominator) > 1e-6f) {
			const float along = ((b * glm::dot(local.direction, w)) - (c * glm::dot(line, w))) / denominator;
			const int32_t step = tool.snap_depth;
			const auto layers = static_cast<int32_t>(std::lround(along / static_cast<float>(step))) * step;
			if (tool.tool == k_tool_extrude) {
				tool.depth = layers >= 0 ? std::max(step, layers) : std::min(-step, layers);
			} else if (tool.tool == k_tool_buildup) {
				tool.depth = std::max(step, layers);
			} else {
				tool.depth = std::min(-step, layers);
			}
		}
	}

	if (tool.phase == Phase::box || tool.phase == Phase::height) {
		overlays.tool_root = shape->uid();
		if (tool.tool == k_tool_extrude) {
			updatePreview(workspace, tool, tool.depth > 0 ? uint8_t {0} : uint8_t {1});
		} else {
			updatePreview(workspace, tool, boxToolKind(tool.tool));
		}
		return;
	}

	if (tool.phase == Phase::cut) {
		const std::optional<editor::Ray> start = workspace.mouseRay(tool.cut_start);
		if (!start.has_value() || glm::distance(tool.cut_start, workspace.mouse()) < 4.0f) {
			return;
		}
		const ShapeRay a = voxelShapeRay(*shape, *start);
		const glm::vec3 normal = glm::cross(a.direction, local.direction);
		if (glm::dot(normal, normal) < 1e-12f) {
			return;
		}
		const glm::vec3 n = glm::normalize(normal);
		tool.cut_plane = glm::vec4(n, -glm::dot(n, a.origin));
		overlays.cut_active = true;
		overlays.cut_root = shape->uid();
		overlays.cut_plane = tool.cut_plane;
	}
}

auto VoxelTool::mouseButton(IWorkspace& workspace, u32 button, bool pressed, int mods) -> bool {
	State& state_ref = state(workspace);
	const uint32_t tool = state_ref.tool;
	if (button != k_left_button) {
		return false;
	}
	ProceduralVoxel* shape = toolShape(workspace);
	const std::optional<editor::Ray> ray = workspace.mouseRay(workspace.mouse());
	if (shape == nullptr || !ray.has_value()) {
		return false;
	}
	const ShapeRay local = voxelShapeRay(*shape, *ray);
	const bool box_tool = tool == k_tool_buildup || tool == k_tool_carve || tool == k_tool_paint;
	const bool cut_tool = tool == k_tool_split || tool == k_tool_slice;
	Box<Node> root = workspace.root();
	Box<Node> focused = workspace.focused();

	if (tool == k_tool_select || tool == k_tool_move) {
		if (!pressed || !root.exists() || reflect_cast<ProceduralVoxel>(&*root) == nullptr) {
			return false;
		}
		VoxelPiece* piece = shape->pickPiece(local.origin, local.direction);
		workspace.select(piece != nullptr ? piece->box() : Box<Node> {});
		return true;
	}

	const auto cut_targets = [&] {
		std::vector<UID> targets;
		if (focused.exists() && reflect_cast<VoxelPiece>(&*focused) != nullptr) {
			targets.push_back(focused->uid());
		}
		return targets;
	};

	const auto place = [&] {
		const auto [min, max] = state_ref.box();
		if (tool == k_tool_extrude) {
			event::VoxelExtrude extrude;
			extrude.source = state_ref.extrude_source;
			extrude.min = min;
			extrude.max = max;
			extrude.inward = state_ref.depth < 0;
			event::send<event::VoxelExtrude>(extrude);
		} else {
			event::VoxelCreatePiece create;
			Box<Node> home;
			if (focused.exists()) {
				Box<Node> above = parentOf(focused);
				if (reflect_cast<VoxelGroup>(&*focused) != nullptr) {
					home = focused;
				} else if (above.exists() && reflect_cast<VoxelGroup>(&*above) != nullptr) {
					home = above;
				}
			}
			create.parent = home.exists() ? home->uid() : shape->uid();
			create.type = boxToolNodeType(tool);
			create.min = min;
			create.max = max;
			create.script = state_ref.default_script;
			create.mode = state_ref.default_mode;
			if (tool == k_tool_line) {
				create.model = state_ref.default_model;
				create.axis = lineAxisFor(state_ref.anchor, state_ref.current) == LineAxis::y ? 1u : 0u;
			}
			event::send<event::VoxelCreatePiece>(create);
		}
		cancel(workspace);
	};

	switch (state_ref.phase) {
		case Phase::pick_side:
			if (pressed) {
				event::VoxelSplitPieces slice;
				slice.targets = cut_targets();
				slice.plane = state_ref.cut_plane;
				slice.keep = (mods & k_shift_mod) != 0 ? 2 : 1;
				event::send<event::VoxelSplitPieces>(slice);
				cancel(workspace);
			}
			return true;

		case Phase::face:
			if (pressed) {
				state_ref.phase = Phase::part;
				mouseMove(workspace);
			}
			return true;

		case Phase::part:
			if (pressed) {
				state_ref.phase = Phase::height;
				state_ref.dragging = true;
				state_ref.depth = 1;
				mouseMove(workspace);
			}
			return true;

		case Phase::height:
			if (pressed && !state_ref.dragging) {
				place();
			} else if (!pressed && state_ref.dragging) {
				if (state_ref.depth == 1) {
					state_ref.dragging = false;
				} else {
					place();
				}
			}
			return true;

		case Phase::box:
			if (tool == k_tool_line) {
				if (!pressed && state_ref.dragging) {
					place();
				}
				return true;
			}
			if (!pressed && state_ref.dragging) {
				// trackpad support, dragging is akward
				if (state_ref.current == state_ref.anchor) {
					state_ref.dragging = false;
				} else {
					state_ref.phase = Phase::height;
					state_ref.dragging = false;
				}
			} else if (pressed && !state_ref.dragging) {
				state_ref.phase = Phase::height;
			}
			return true;

		case Phase::cut:
			if (!pressed) {
				if (editorOverlays().cut_active && tool == k_tool_split) {
					event::VoxelSplitPieces split;
					split.targets = cut_targets();
					split.plane = state_ref.cut_plane;
					event::send<event::VoxelSplitPieces>(split);
					cancel(workspace);
				} else if (editorOverlays().cut_active) {
					state_ref.phase = Phase::pick_side;
				} else {
					cancel(workspace);
				}
			}
			return true;

		case Phase::idle: break;
	}

	if (!box_tool && !cut_tool && tool != k_tool_bucket && tool != k_tool_line) {
		return tool == k_tool_extrude;
	}
	if (!pressed) {
		return true;
	}

	if (cut_tool) {
		if (!cut_targets().empty()) {
			state_ref.phase = Phase::cut;
			state_ref.cut_start = workspace.mouse();
		}
		return true;
	}

	const std::optional<VolumeHit> hit = voxelShapeHit(*shape, local);

	if (tool == k_tool_bucket) {
		if (hit.has_value()) {
			event::VoxelBucketFill fill;
			fill.target = shape->uid();
			fill.voxel = hit->voxel;
			fill.id = state_ref.paint_id;
			event::send<event::VoxelBucketFill>(fill);
		}
		return true;
	}

	state_ref.face_min = glm::ivec3(std::numeric_limits<int32_t>::min());
	state_ref.face_max = glm::ivec3(std::numeric_limits<int32_t>::max());

	if (tool == k_tool_line) {
		state_ref.line_tile = VoxelLine::tileSizeOf(assets::load<VoxelModel>(state_ref.default_model));
		if (glm::any(glm::lessThan(state_ref.line_tile, glm::ivec3(1)))) {
			TOAST_WARN("Voxel", "The Line tool needs a voxel model to repeat, pick one in the toolbar");
			return true;
		}
		glm::ivec3 cell;
		int32_t layer = 0;
		if (hit.has_value()) {
			layer = hit->voxel.z + hit->normal.z;
			cell = glm::ivec3(hit->voxel.x + hit->normal.x, hit->voxel.y + hit->normal.y, layer);
		} else {
			const std::optional<glm::ivec3> ground = voxelCellOnPlane(local, 2, 0.0f);
			if (!ground.has_value()) {
				return true;
			}
			cell = *ground;
			layer = 0;
		}
		cell.z = layer;
		state_ref.axis = 2;
		state_ref.sign = 1;
		state_ref.surface = layer - 1;
		state_ref.plane = static_cast<float>(layer);
		state_ref.anchor = cell;
		state_ref.current = cell;
		state_ref.snap_plane = voxelSnapStep(workspace.translateSnap());
		state_ref.snap_depth = 1;
		state_ref.depth = 1;
		state_ref.dragging = true;
		state_ref.phase = Phase::box;

		EditorOverlays& line_overlays = editorOverlays();
		line_overlays.tool_root = shape->uid();
		line_overlays.tool_box_color = boxToolColor(tool);
		updatePreview(workspace, state_ref, boxToolKind(tool));
		return true;
	}

	if (hit.has_value()) {
		int axis = 2;
		if (hit->normal.x != 0) {
			axis = 0;
		} else if (hit->normal.y != 0) {
			axis = 1;
		}
		state_ref.axis = axis;
		state_ref.sign = hit->normal[axis];
		state_ref.surface = hit->voxel[axis];
		state_ref.plane = static_cast<float>(hit->voxel[axis] + (state_ref.sign > 0 ? 1 : 0));
		state_ref.anchor = hit->voxel;
	} else {
		const std::optional<glm::ivec3> ground = voxelCellOnPlane(local, 2, 0.0f);
		if (!ground.has_value()) {
			return true;
		}
		// ground is top of a face under z 0 so buildup starts on layer 0
		state_ref.axis = 2;
		state_ref.sign = 1;
		state_ref.surface = -1;
		state_ref.plane = 0.0f;
		state_ref.anchor = *ground;
	}
	state_ref.snap_plane = voxelSnapStep(workspace.translateSnap());
	state_ref.snap_depth = state_ref.snap_plane;
	state_ref.current = state_ref.anchor;
	state_ref.depth = (tool == k_tool_buildup ? 1 : -1) * state_ref.snap_depth;
	state_ref.dragging = true;
	state_ref.phase = Phase::box;

	EditorOverlays& overlays = editorOverlays();
	overlays.tool_root = shape->uid();
	overlays.tool_box_color = boxToolColor(tool);
	updatePreview(workspace, state_ref, boxToolKind(tool));
	return true;
}

void VoxelTool::subscribe() {
	// same as picking the volume with the Select tool
	const auto select_created = [](IWorkspace& workspace, const Box<Node>& node) {
		if (!node.exists() || voxelPieceOf(node) == nullptr) {
			return;
		}
		workspace.select(node);
	};

	m_listener.subscribe<event::SetVoxelTool>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		State& tool = state(*workspace);
		if (e.tool != tool.tool) {
			cancel(*workspace);
		}
		// selecting a piece picks its color so do not resend everything
		const auto mode = static_cast<uint8_t>(std::min(e.default_mode, 3u));
		const bool only_colour = e.tool == tool.tool && e.default_script == tool.default_script && mode == tool.default_mode &&
		                         e.default_model == tool.default_model;
		tool.tool = e.tool;
		tool.paint_id = static_cast<uint8_t>(std::clamp(e.paint_id, 1u, 255u));
		tool.default_script = e.default_script;
		tool.default_mode = mode;
		tool.default_model = e.default_model;
		Box<Node> root = workspace->root();
		if (auto* shape = root.exists() ? reflect_cast<ProceduralVoxel>(&*root) : nullptr; shape && !only_colour) {
			shape->sendLayout();
		}
		return true;
	});

	// overlays are global so only the active workspace applies them
	m_listener.subscribe<event::SetVoxelEditorOverlays>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		EditorOverlays& overlays = editorOverlays();
		overlays.surface_unit_grid = e.unit_grid;
		overlays.surface_voxel_grid = e.voxel_grid;
		overlays.volume_edges = e.edges;
		overlays.voxel_edges = e.voxel_edges;
		overlays.projections = e.projections;
		m_overlay_owner = workspace->handle();
		Box<Node> root = workspace->root();
		if (auto* shape = root.exists() ? reflect_cast<ProceduralVoxel>(&*root) : nullptr) {
			shape->sendLayout();
		}
		return true;
	});

	m_listener.subscribe<event::SetVoxelCutPreview>([this](const auto& e) {
		if (m_host.active() == nullptr) {
			return false;
		}
		EditorOverlays& overlays = editorOverlays();
		overlays.cut_root = e.root;
		overlays.cut_active = e.active;
		overlays.cut_plane = e.plane;
		return true;
	});

	m_listener.subscribe<event::VoxelSetPieceBounds>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		auto target = workspace->find(e.target);
		VoxelPiece* piece = voxelPieceOf(target);
		if (piece == nullptr) {
			TOAST_WARN("Voxel", "VoxelSetPieceBounds: {} is not a piece", e.target.get());
			return true;
		}
		const EditBounds before = pieceBounds(*piece);
		const bool moved = before.max - before.min == glm::max(e.min, e.max) - glm::min(e.min, e.max);
		workspace->record(voxelHistory(HistoryOperation::change_value, target, moved ? "Volume moved" : "Volume resized"), [&] {
			placePiece(*piece, piecePlacement(*piece).orientation, e.min, e.max);
		});
		return true;
	});

	m_listener.subscribe<event::VoxelCreatePiece>([this, select_created](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		auto source = e.source.data() != 0 ? workspace->find(e.source) : Box<Node> {};
		auto parent = workspace->find(e.parent);
		if (voxelPieceOf(source) == nullptr) {
			const bool valid_parent = parent.exists() && (reflect_cast<ProceduralVoxel>(&*parent) != nullptr ||
			                                              reflect_cast<VoxelGroup>(&*parent) != nullptr);
			if (!valid_parent || std::ranges::find(k_volume_types, e.type) == k_volume_types.end()) {
				TOAST_WARN("Voxel", "VoxelCreatePiece: needs a ProceduralVoxel or group parent and a volume type");
				return true;
			}
		}

		Box<Node> made;
		workspace->record(voxelHistory(HistoryOperation::create, source, "Volume added"), [&] {
			LatticeOrientation orientation;
			if (VoxelPiece* from = voxelPieceOf(source)) {
				orientation = piecePlacement(*from).orientation;
				made = workspace->duplicateNode(source, parentOf(source), true);
			} else {
				made = workspace->createNode(parent, e.type);
			}
			if (VoxelPiece* piece = voxelPieceOf(made)) {
				piece->setClipPlanes({});
				auto* line = voxelPieceOf(source) == nullptr ? reflect_cast<VoxelLine>(piece) : nullptr;
				if (line != nullptr) {
					line->setAxis(e.axis == 1 ? LineAxis::y : LineAxis::x);
				}
				placePiece(*piece, orientation, e.min, e.max);
				if (e.script.data() != 0) {
					piece->setShapeScript(assets::load<assets::Script>(e.script));
				}
				if (line != nullptr && e.model.data() != 0) {
					line->setModel(assets::load<VoxelModel>(e.model));
				}
				if (voxelPieceOf(source) == nullptr) {
					if (auto* fill = reflect_cast<FillVolume>(piece)) {
						fill->setMode(static_cast<WriteMode>(std::min(e.mode, 3u)));
					} else if (line != nullptr) {
						line->setMode(static_cast<WriteMode>(std::min(e.mode, 3u)));
					}
				}
			}
		});
		select_created(*workspace, made);
		workspace->refreshHierarchy();
		return true;
	});

	m_listener.subscribe<event::VoxelExtrude>([this, select_created](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		auto source = workspace->find(e.source);
		VoxelPiece* from = voxelPieceOf(source);
		if (from == nullptr) {
			TOAST_WARN("Voxel", "VoxelExtrude: {} is not a piece", e.source.get());
			return true;
		}
		const State& tool = state(*workspace);

		Box<Node> extruded;
		workspace->record(voxelHistory(HistoryOperation::create, source, e.inward ? "Extruded in" : "Extruded"), [&] {
			Box<Node> parent = parentOf(source);
			Box<Node> group = reflect_cast<VoxelGroup>(&*parent) != nullptr
			                      ? parent
			                      : wrapInGroup(*workspace, source, std::string(source->name()) + " extrusion");

			Box<Node> made = workspace->createNode(group, e.inward ? "voxel::CarveVolume" : "voxel::FillVolume");
			extruded = made;
			if (auto* volume = made.exists() ? reflect_cast<VoxelVolume>(&*made) : nullptr) {
				volume->name(e.inward ? "Extruded in" : "Extruded");
				if (tool.default_script.data() != 0) {
					volume->setShapeScript(assets::load<assets::Script>(tool.default_script));
				}
				if (auto* source_volume = reflect_cast<VoxelVolume>(from)) {
					volume->setId(source_volume->getId());
				} else {
					volume->setId(tool.paint_id);
				}
				placePiece(*volume, {}, e.min, e.max);
			}
		});
		select_created(*workspace, extruded);
		workspace->refreshHierarchy();
		return true;
	});

	m_listener.subscribe<event::VoxelSplitPieces>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		if (glm::dot(glm::vec3(e.plane), glm::vec3(e.plane)) <= 0.0f) {
			return true;
		}
		const char* subject = e.keep == 0 ? "Split" : "Slice";
		workspace->record(voxelHistory(HistoryOperation::duplicate, {}, subject), [&] {
			for (const UID& uid : e.targets) {
				auto target = workspace->find(uid);
				VoxelPiece* piece = voxelPieceOf(target);
				if (piece == nullptr) {
					continue;
				}
				const glm::vec4 plane = planeToPiece(e.plane, piecePlacement(*piece));

				if (const Volume* grid = piece->grid()) {
					const auto voxels_kept = [&](glm::vec4 side) {
						Volume half = Volume::instanceOf(*grid);
						const std::array<glm::vec4, 1> planes {side};
						clipByPlanes(half, planes);
						return half.solidVoxelCount();
					};
					if (voxels_kept(plane) == 0 || voxels_kept(complementPlane(plane)) == 0) {
						continue;
					}
				}

				const Box<Node> parent =
				    e.keep == 0 ? wrapInGroup(*workspace, target, std::string(target->name()) + " split") : parentOf(target);
				Box<Node> copy = workspace->duplicateNode(target, parent, true);
				VoxelPiece* other = voxelPieceOf(copy);
				if (other == nullptr) {
					continue;
				}

				std::vector<glm::vec4> kept = piece->clipPlanes();
				std::vector<glm::vec4> rest = kept;
				kept.push_back(plane);
				rest.push_back(complementPlane(plane));
				piece->setClipPlanes(std::move(kept));
				other->setClipPlanes(std::move(rest));

				if (e.keep != 0) {
					Box<Node> kept_box = e.keep == 1 ? target : copy;
					Box<Node> dropped_box = e.keep == 1 ? copy : target;
					dropped_box->enabled(false);
					workspace->reparent(dropped_box, kept_box, kept_box->children().size());
					if (auto* dropped = voxelPieceOf(dropped_box)) {
						dropped->position = glm::vec3(0.0f);
						dropped->rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
						dropped->scale = glm::vec3(1.0f);
						dropped->syncTransform();
					}
				}
			}
		});
		workspace->refreshHierarchy();
		return true;
	});

	m_listener.subscribe<event::VoxelRotatePieces>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		const glm::mat3 turn = voxelQuarterTurn(std::min(e.axis, 2u), e.turns);
		workspace->record(voxelHistory(HistoryOperation::change_value, {}, "Rotated"), [&] {
			for (const UID& uid : e.targets) {
				VoxelPiece* piece = voxelPieceOf(workspace->find(uid));
				if (piece == nullptr) {
					continue;
				}
				const EditBounds before = pieceBounds(*piece);
				const LatticeOrientation turned = snapOrientation(turn * toMatrix(piecePlacement(*piece).orientation));
				const glm::ivec3 size = piece->nominalSize();
				const glm::ivec3 centre_twice = before.min + before.max + 1;
				glm::ivec3 extent;
				for (int axis = 0; axis < 3; ++axis) {
					extent[axis] = size[turned.source[static_cast<size_t>(axis)]];
				}
				glm::ivec3 min;
				for (int axis = 0; axis < 3; ++axis) {
					min[axis] = voxelFloorHalf(centre_twice[axis] - extent[axis]);
				}
				placePiece(*piece, turned, min, min + extent - 1);
			}
		});
		return true;
	});

	m_listener.subscribe<event::VoxelBucketFill>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}
		auto target = workspace->find(e.target);
		ProceduralVoxel* shape = target.exists() ? reflect_cast<ProceduralVoxel>(&*target) : nullptr;
		if (shape == nullptr && target.exists()) {
			shape = owningProceduralVoxel(*target);
		}
		if (shape == nullptr || !shape->solidBounds().has_value()) {
			TOAST_WARN("Voxel", "Bucket needs a ProceduralVoxel with voxels");
			return true;
		}

		// walk the third from the near side to the first solid voxel
		glm::ivec3 seed = e.voxel;
		if (e.search && e.search_axis < 3) {
			glm::ivec3 step(0);
			step[e.search_axis] = e.search_step;
			const int32_t limit = static_cast<int32_t>(shape->getSize()[e.search_axis]) + 1;
			for (int32_t i = 0; i < limit && !shape->isSolidAtVoxel(seed); ++i) {
				seed += step;
			}
		}
		if (!shape->isSolidAtVoxel(seed)) {
			return true;
		}

		Box<Node> shape_box = shape->box();
		workspace->record(voxelHistory(HistoryOperation::create, shape_box, "Bucket fill"), [&] {
			Box<Node> made = workspace->createNode(shape_box, "voxel::VoxelBucket");
			if (auto* bucket = made.exists() ? reflect_cast<VoxelBucket>(&*made) : nullptr) {
				bucket->setId(static_cast<int>(std::min(e.id, 255u)));
				bucket->position = (glm::vec3(seed) + 0.5f) * k_voxel_size;
				bucket->syncTransform();
			}
		});
		workspace->refreshHierarchy();
		return true;
	});

	m_listener.subscribe<event::VoxelCollapsePieces>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}

		std::vector<VoxelPiece*> pieces;
		std::vector<Box<Node>> boxes;
		ProceduralVoxel* shape = nullptr;
		for (const UID& uid : e.targets) {
			auto target = workspace->find(uid);
			VoxelPiece* piece = voxelPieceOf(target);
			ProceduralVoxel* owner = piece != nullptr ? owningProceduralVoxel(*piece) : nullptr;
			if (owner == nullptr || (shape != nullptr && owner != shape)) {
				continue;
			}
			shape = owner;
			pieces.push_back(piece);
			boxes.push_back(target);
		}
		if (shape == nullptr) {
			TOAST_WARN("Voxel", "Bake needs pieces of one ProceduralVoxel");
			return true;
		}
		const std::vector<Box<Node>> selected_boxes = boxes;
		std::erase_if(boxes, [&](const Box<Node>& candidate) {
			Box<Node> ancestor = parentOf(candidate);
			while (ancestor.exists() && &*ancestor != shape) {
				if (std::ranges::find(selected_boxes, ancestor) != selected_boxes.end()) {
					return true;
				}
				ancestor = parentOf(ancestor);
			}
			return false;
		});

		std::optional<ProceduralVoxel::Composed> composed = shape->composePieces(pieces);
		if (!composed.has_value()) {
			TOAST_WARN("Voxel", "Bake: the pieces draw nothing");
			return true;
		}
		const std::vector<uint8_t> bytes =
		    VoxelModel::capture(composed->volume, shape->paletteUid())->serialize(assets::SaveMode::editor);
		if (!assets::saveBytes(e.path, bytes)) {
			TOAST_WARN("Voxel", "Bake could not write {}", e.path);
			return true;
		}
		event::VoxelBakeCompleted completed;
		completed.path = e.path;
		event::send<event::VoxelBakeCompleted>(completed);
		const std::optional<UID> model_uid = assets::resolveURI(e.path);
		if (!model_uid.has_value()) {
			TOAST_WARN("Voxel", "Bake: {} is not in the asset manifest", e.path);
			return true;
		}

		Box<Node> shape_box = shape->box();
		workspace->record(voxelHistory(HistoryOperation::create, shape_box, "Baked"), [&] {
			Box<Node> first = boxes.front();
			Box<Node> first_parent = parentOf(first);
			Box<Node> mesh_box = workspace->createNode(first_parent, "voxel::VoxelMesh");
			if (auto* mesh = reflect_cast<VoxelMesh>(&*mesh_box)) {
				mesh->name("Baked");
				mesh->setModel(assets::load<VoxelModel>(*model_uid));
				placePiece(*mesh, {}, composed->origin, composed->origin);
				workspace->reparent(mesh_box, first_parent, indexOf(first_parent, first));
			}
			for (Box<Node>& box : boxes) {
				workspace->detach(box);
				workspace->destroyTree(box);
			}
		});
		workspace->refreshHierarchy();
		return true;
	});

	m_listener.subscribe<event::VoxelBake>([this](const event::VoxelBake& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}

		Box<Node> target = workspace->find(e.target);
		auto* shape = target.exists() ? reflect_cast<ProceduralVoxel>(&*target) : nullptr;
		if (shape == nullptr) {
			TOAST_WARN("Voxel", "Bake needs a ProceduralVoxel");
			return true;
		}

		// c# makes all of the files and c++ writes the contents
		// dw bro give up if u can't make it
		// alexey ahh algorithm
		const auto give_up = [&](std::string_view reason) {
			TOAST_WARN("Voxel", "Bake: {}", reason);
			event::VoxelBakeCompleted done;
			done.unused.push_back(e.path);
			if (!e.base_path.empty()) {
				done.unused.push_back(e.base_path);
			}
			for (const event::VoxelBakePiece& piece : e.pieces) {
				done.unused.push_back(piece.path);
			}
			event::send<event::VoxelBakeCompleted>(done);
		};

		Box<Node> parent = parentOf(target);
		const bool at_root = !parent.exists();

		try {
			if (e.pieces.empty() && e.base_path.empty()) {
				const std::optional<ProceduralVoxel::Composed> composed = shape->composeAll();
				if (!composed.has_value()) {
					give_up("the ProceduralVoxel draws nothing");
					return true;
				}
				const std::vector<uint8_t> bytes =
				    VoxelModel::capture(composed->volume, shape->paletteUid())->serialize(assets::SaveMode::editor);
				if (!assets::saveBytes(e.path, bytes)) {
					TOAST_WARN("Voxel", "Bake could not write {}", e.path);
					give_up("nothing was written");
					return true;
				}
				event::VoxelBakeCompleted completed;
				completed.path = e.path;
				event::send<event::VoxelBakeCompleted>(completed);
				return true;
			}

			struct Written {
				glm::ivec3 origin {0};
				UID model;
			};
			// by piece
			std::unordered_map<uint64_t, Written> written;
			std::unordered_set<uint64_t> used_files;

			{
				std::unordered_map<uint64_t, std::string_view> paths;
				for (const event::VoxelBakePiece& piece : e.pieces) {
					paths[piece.uid.data()] = piece.path;
				}

				std::vector<ProceduralVoxel::BakedPart> parts = shape->bakeParts();
				for (const ProceduralVoxel::BakedPart& part : parts) {
					std::string_view path;
					if (part.key == 0) {
						path = e.base_path;
					} else if (const auto found = paths.find(part.lead); found != paths.end()) {
						path = found->second;
						used_files.insert(part.lead);
					}
					if (path.empty()) {
						continue;
					}

					const std::vector<uint8_t> bytes =
					    VoxelModel::capture(*part.volume, shape->paletteUid())->serialize(assets::SaveMode::editor);
					if (!assets::saveBytes(path, bytes)) {
						TOAST_WARN("Voxel", "Bake could not write {}", path);
						continue;
					}
					const std::optional<UID> model_uid = assets::resolveURI(path);
					if (!model_uid.has_value()) {
						TOAST_WARN("Voxel", "Bake: {} is not in the asset manifest", path);
						continue;
					}
					written.emplace(part.key, Written {.origin = part.origin, .model = *model_uid});

					event::VoxelBakeCompleted completed;
					completed.path = std::string(path);
					event::send<event::VoxelBakeCompleted>(completed);
				}
			}

			if (written.empty()) {
				give_up("the ProceduralVoxel draws nothing");
				return true;
			}

			event::VoxelBakeCompleted leftovers;
			if (!e.replace) {
				leftovers.unused.push_back(e.path);
			}
			if (!e.base_path.empty() && !written.contains(0)) {
				leftovers.unused.push_back(e.base_path);
			}
			for (const event::VoxelBakePiece& piece : e.pieces) {
				if (!used_files.contains(piece.uid.data())) {
					leftovers.unused.push_back(piece.path);
				}
			}
			if (!leftovers.unused.empty()) {
				event::send<event::VoxelBakeCompleted>(leftovers);
			}
			if (!e.replace) {
				return true;
			}

			const auto copy_fields = [](Node& from, Node& to) {
				constexpr std::array<std::string_view, 9> k_skipped {
				  "m_uid", "m_parent", "m_source_prefab", "m_name", "m_model", "position", "rotation", "scale", "m_script_group"
				};
				from.info()->forEachBaseType([&](const toast::NodeInfo& level) {
					for (const auto& f : level.all_fields) {
						if (!f.get || f.hasAttribute("ReadOnly") || f.hasAttribute("NoSerialize") ||
						    std::ranges::find(k_skipped, std::string_view(f.name)) != k_skipped.end()) {
							continue;
						}
						const toast::FieldInfo* destination = to.info()->getField(f.name);
						if (destination != nullptr && destination->set && destination->value_type == f.value_type &&
						    destination->is_array == f.is_array) {
							destination->set(&to, f.get(&from));
						}
					}
				});
			};

			// groups stay groups
			// every other piece becomes a VoxelNode
			const auto build_tree = [&](Box<Node> into) -> Box<Node> {
				shape->syncTransform();
				Box<Node> root = workspace->createNode(into, "toast::Node3D");
				auto* root_3d = root.exists() ? reflect_cast<toast::Node3D>(&*root) : nullptr;
				if (root_3d == nullptr) {
					return {};
				}
				if (at_root) {
					// take it out of the shape before the mirror walks its children
					workspace->detach(root);
				} else {
					root_3d->position = shape->position;
					root_3d->rotation = shape->rotation;
					root_3d->scale = shape->scale;
				}
				root->name(shape->name());
				root_3d->syncTransform();

				const auto make_model = [&](Box<Node> into, const glm::mat4& into_to_shape, std::string_view name, const Written& model) {
					Box<Node> made = workspace->createNode(into, "voxel::VoxelNode");
					auto* voxels = made.exists() ? reflect_cast<VoxelNode>(&*made) : nullptr;
					if (voxels == nullptr) {
						return;
					}
					made->name(name);
					copy_fields(*shape, *voxels);
					voxels->setModel(assets::load<VoxelModel>(model.model));

					const glm::mat4 local =
					    glm::inverse(into_to_shape) * glm::translate(glm::mat4(1.0f), glm::vec3(model.origin) * k_voxel_size);
					voxels->position = glm::vec3(local[3]);
					voxels->rotation = glm::normalize(glm::quat_cast(glm::mat3(local)));
					voxels->scale = glm::vec3(1.0f);
					voxels->syncTransform();
				};

				if (const auto base = written.find(0); base != written.end()) {
					make_model(root, glm::mat4(1.0f), "Model", base->second);
				}

				mirrorBaked(
				    *shape,
				    root,
				    {
				      .add_group =
				          [&](Box<Node> into, std::string_view name) {
					          Box<Node> made = workspace->createNode(into, "toast::Node3D");
					          if (made.exists()) {
						          made->name(name);
					          }
					          return made;
				          },
				      .add_model =
				          [&](const Box<Node>& into, const glm::mat4& into_to_shape, std::string_view name, uint64_t key) {
					          if (const auto found = written.find(key); found != written.end()) {
						          make_model(into, into_to_shape, name, found->second);
					          }
				          },
				      .move = [&](const Box<Node>& node, Box<Node> into) -> Box<Node> {
					      if (at_root) {
						      return workspace->duplicateNode(node, into, false);
					      }
					      workspace->reparent(node, into, into->children().size());
					      return node;
				      },
				    }
				);
				return root;
			};

			if (at_root) {
				Box<Node> root = build_tree(target);
				if (root.exists()) {
					const assets::Prefab prefab(*root);
					if (!assets::saveBytes(e.path, prefab.serialize(assets::SaveMode::editor))) {
						TOAST_WARN("Voxel", "Bake could not write {}", e.path);
					} else if (const std::optional<UID> prefab_uid = assets::resolveURI(e.path)) {
						assets::replacePrefab(*prefab_uid, prefab);
					}
					workspace->destroyTree(root);
				}
				return true;
			}

			workspace->record(voxelHistory(HistoryOperation::promote, target, "Baked"), [&] {
				const usize index = indexOf(parent, target);

				Box<Node> root = build_tree(parent);
				if (!root.exists()) {
					return;
				}

				workspace->detach(target);
				workspace->destroyTree(target);

				// prefab replaces the shape
				Box<Node> instance = workspace->promoteNode(root, e.path);
				if (instance.exists()) {
					workspace->reparent(instance, parent, index);
				}
			});
			workspace->refreshHierarchy();
		} catch (const std::exception& error) { TOAST_WARN("Voxel", "Bake failed: {}", error.what()); }
		return true;
	});

	m_listener.subscribe<event::WorkspaceConvertToProceduralVoxel>([this](const auto& e) {
		IWorkspace* workspace = m_host.active();
		if (workspace == nullptr) {
			return false;
		}

		const auto fail = [&](std::string_view reason) {
			TOAST_WARN("World", "Edit Voxel: {}", reason);
			event::ProceduralVoxelPromoted failed;
			failed.workspace_handle = workspace->handle();
			failed.error = std::string(reason);
			event::send<event::ProceduralVoxelPromoted>(failed);
		};

		auto target = workspace->find(e.target);
		if (not target.exists() || reflect_cast<VoxelNode>(&*target) == nullptr) {
			fail("the target is not a VoxelNode");
			return true;
		}
		if (not parentOf(target).exists()) {
			fail("the root of a workspace cannot become a prefab");
			return true;
		}

		editor::HistoryEntry history_context = voxelHistory(HistoryOperation::promote, target, "Edit voxel");
		history_context.current_value = e.path;
		workspace->record(std::move(history_context), [&] {
			Box<Node> converted = reflect_cast<ProceduralVoxel>(&*target) != nullptr
			                          ? target
			                          : workspace->retypeNode(target, "voxel::ProceduralVoxel", true);
			auto* shape = reflect_cast<ProceduralVoxel>(&*converted);

			if (const VoxelModel* model = shape->resolvedModel()) {
				if (shape->getPalette().uid().data() == 0 && model->paletteUid() != 0) {
					// keep model colors as the palette or pieces fall back to the default
					shape->setPalette(assets::load<VoxelPalette>(UID(model->paletteUid())));
				}
				Box<Node> mesh_box = workspace->createNode(converted, "voxel::VoxelMesh");
				if (auto* mesh = reflect_cast<VoxelMesh>(&*mesh_box)) {
					mesh->name("Model");
					mesh->setModel(shape->getModel());
				}
				shape->setModel({});
			}

			workspace->promoteNode(converted, e.path);
		});

		const std::optional<UID> uid = assets::resolveURI(e.path);
		event::ProceduralVoxelPromoted promoted;
		promoted.workspace_handle = workspace->handle();
		promoted.prefab_uid = uid.value_or(UID {});
		promoted.success = uid.has_value();
		event::send<event::ProceduralVoxelPromoted>(promoted);
		TOAST_INFO("World", "Converted to a ProceduralVoxel prefab at {}", e.path);
		return true;
	});
}

}
