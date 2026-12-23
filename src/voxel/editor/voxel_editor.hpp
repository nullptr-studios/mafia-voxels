/**
 * @file voxel_editor.hpp
 * @author Xein
 * @date 15 Dec 2026
 */

#pragma once

#include <memory>
#include <toast/engine_defs.hpp>
#include <vector>

namespace editor {
class IWorkspaceHost;
}

namespace voxel {

class VoxelTool;

// hooks the voxel tools into the editor while its workspace host is around
class VoxelEditor {
public:
	VoxelEditor();
	~VoxelEditor();

	VoxelEditor(const VoxelEditor&) = delete;
	auto operator=(const VoxelEditor&) -> VoxelEditor& = delete;

	void update();
	void unload();

private:
	void attach(editor::IWorkspaceHost& host);
	void detach(bool host_alive);

	editor::IWorkspaceHost* m_host = nullptr;
	u64 m_instance = 0;
	std::unique_ptr<VoxelTool> m_tool;
	std::vector<u64> m_registrations;
};

}
