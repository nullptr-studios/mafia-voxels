/**
 * @file voxel_tool.hpp
 * @author Xein
 * @date 15 Dec 2026
 */

#pragma once

#include <editor/workspace_host.hpp>
#include <glm/glm.hpp>
#include <limits>
#include <toast/events/listener.hpp>
#include <toast/uid.hpp>
#include <toast/world/box.hpp>
#include <unordered_map>
#include <utility>

namespace voxel {

class ProceduralVoxel;

// the carve fill paint split and bake tools of a workspace with input from the editor host
class VoxelTool final : public editor::IWorkspaceTool {
public:
	explicit VoxelTool(editor::IWorkspaceHost& host);
	~VoxelTool();

	// destroys previews still alive and only while the host is
	void release();

	VoxelTool(const VoxelTool&) = delete;
	auto operator=(const VoxelTool&) -> VoxelTool& = delete;

	[[nodiscard]]
	auto hovering(editor::IWorkspace& workspace) -> bool override;
	[[nodiscard]]
	auto busy(editor::IWorkspace& workspace) -> bool override;
	void mouseMove(editor::IWorkspace& workspace) override;
	auto mouseButton(editor::IWorkspace& workspace, u32 button, bool pressed, int mods) -> bool override;
	void key(editor::IWorkspace& workspace, int key, int action) override;
	void cancel(editor::IWorkspace& workspace) override;
	[[nodiscard]]
	auto picksNodes(editor::IWorkspace& workspace) -> bool override;
	void closing(editor::IWorkspace& workspace) override;
	void tick(editor::IWorkspace& workspace) override;

	struct State {
		enum class Phase : uint8_t {
			idle,
			face,
			part,
			box,
			height,
			cut,
			pick_side,
		};

		uint32_t tool = 0;
		uint8_t paint_id = 1;
		toast::UID default_script;
		uint8_t default_mode = 0;
		toast::UID default_model;
		glm::ivec3 line_tile {1};
		Phase phase = Phase::idle;
		bool dragging = false;
		toast::UID extrude_source;
		int axis = 2;
		int32_t surface = 0;
		float plane = 0.0f;
		int32_t sign = 1;
		int32_t depth = 1;
		int32_t snap_plane = 1;
		int32_t snap_depth = 1;
		glm::ivec3 anchor {0};
		glm::ivec3 current {0};
		glm::ivec3 face_min {std::numeric_limits<int32_t>::min()};
		glm::ivec3 face_max {std::numeric_limits<int32_t>::max()};
		int cut_axis = 0;
		int32_t cut_at = 0;
		glm::vec2 cut_start {0.0f};
		glm::vec4 cut_plane {0.0f};

		toast::Box<toast::Node> preview;

		[[nodiscard]]
		auto box() const -> std::pair<glm::ivec3, glm::ivec3>;
	};

private:
	auto state(editor::IWorkspace& workspace) -> State&;

	[[nodiscard]]
	static auto toolShape(editor::IWorkspace& workspace) -> ProceduralVoxel*;
	void updatePreview(editor::IWorkspace& workspace, State& tool, uint8_t kind);
	static auto wrapInGroup(editor::IWorkspace& workspace, toast::Box<toast::Node> node, std::string_view name)
	    -> toast::Box<toast::Node>;
	void subscribe();

	editor::IWorkspaceHost& m_host;
	std::unordered_map<u64, State> m_states;
	// overlays are global so the workspace that set them owns them
	u64 m_overlay_owner = 0;
	event::Listener m_listener;
};

}
