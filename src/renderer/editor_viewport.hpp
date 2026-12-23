/**
 * @file editor_viewport.hpp
 * @author Xein
 * @date 15 Dec 2026
 */

#pragma once

#include <editor/viewport.hpp>
#include <memory>
#include <toast/events/listener.hpp>

namespace renderer {

class Camera;
class GizmoDrawExchange;

// what the editor draws its viewport through and only provided while the editor runs
class EditorViewport final : public editor::IViewport {
public:
	/**
	 * @brief Makes the viewport the editor draws through.
	 * @param gizmo  Where setGizmoDrawList() publishes for the gizmo pass, or null when there's no pass.
	 */
	explicit EditorViewport(std::shared_ptr<GizmoDrawExchange> gizmo = nullptr);
	~EditorViewport();

	EditorViewport(const EditorViewport&) = delete;
	auto operator=(const EditorViewport&) -> EditorViewport& = delete;

	void setOwner(const toast::INodeOwner* owner) override;
	void setSecondaryOwner(const toast::INodeOwner* owner, const glm::mat4& transform, const toast::Node* hidden) override;
	[[nodiscard]]
	auto secondaryOwner() const -> const toast::INodeOwner* override;
	void setOutlined(std::vector<u64> rids) override;
	void setGameView(bool game_view) override;
	void setDebugDrawEnabled(bool enabled) override;
	void setCameraOverride(const editor::CameraView* camera) override;
	[[nodiscard]]
	auto activeCamera() const -> std::optional<editor::CameraView> override;
	[[nodiscard]]
	auto size() const -> glm::vec2 override;

	auto getFrame(void* dst, u32 dst_capacity, editor::ViewportFrame* out) -> int override;
	void requestReadback() override;
	void resize(u32 width, u32 height) override;
	auto enableShared(u64 adapter_luid, const u8* adapter_uuid) -> bool override;
	void disableShared() override;
	auto getSharedFrame(editor::ViewportSharedFrame* out) -> int override;
	auto exportSharedSlot(u64 generation, u32 slot, editor::ViewportSharedHandles* out) -> bool override;
	auto holdSharedSlot(u64 generation, u32 slot, u64 frame_id) -> bool override;
	void releaseSharedSlot(u64 generation, u32 slot, bool consumed) override;
	void setWindowState(bool focused, bool minimized) override;

	[[nodiscard]]
	auto debugViews() const -> std::vector<editor::DebugView> override;
	void setDebugView(u32 id) override;

	/**
	 * @brief True while the gizmo pass has its shader, so the editor hands the gizmo over instead of drawing debug lines.
	 * @return Whether setGizmoDrawList() is drawn.
	 */
	[[nodiscard]]
	auto supportsGizmoPass() const -> bool override;

	/**
	 * @brief Copies the gizmo for the gizmo pass, which draws it on the render thread.
	 * @param list  This frame's gizmo, or null to draw none.
	 */
	void setGizmoDrawList(const editor::GizmoDrawList* list) override;

private:
	// the renderer draws from a camera node so the override view lands in one it owns
	std::unique_ptr<Camera> m_override;
	// the editor toolbar lists the passes and switches them
	event::Listener m_passes;
	// shared with the gizmo pass, which reads it on the render thread
	std::shared_ptr<GizmoDrawExchange> m_gizmo;
};

}
