/**
 * @file scene_state.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include <glm/glm.hpp>
#include <mutex>
#include <optional>
#include <toast/module.hpp>
#include <unordered_map>

namespace toast {
class INodeOwner;
class Node;
class Node3D;
}

namespace renderer {

class SceneState {
public:
	SceneState();
	~SceneState();

	SceneState(const SceneState&) = delete;
	auto operator=(const SceneState&) -> SceneState& = delete;

	void setPose(const toast::Node3D& node, const glm::mat4& world);
	void clearPose(const toast::Node3D& node);
	[[nodiscard]]
	auto pose(const toast::Node3D& node) const -> std::optional<glm::mat4>;

	void setCamera(const toast::INodeOwner& owner, toast::Node3D& camera);
	void clearCamera(const toast::INodeOwner& owner, const toast::Node3D* only_if);
	[[nodiscard]]
	auto camera(const toast::INodeOwner& owner) const -> toast::Node3D*;
	[[nodiscard]]
	auto anyCamera() const -> toast::Node3D*;

	void removeModule(toast::ModuleId module);

	static void install(SceneState* state) noexcept;
	[[nodiscard]]
	static auto current() noexcept -> SceneState*;

private:
	struct Pose {
		glm::mat4 world {1.0F};
		toast::ModuleId module;
	};

	struct Camera {
		toast::Node3D* node = nullptr;
		toast::ModuleId module;
	};

	mutable std::mutex m_mutex;
	std::unordered_map<const toast::Node3D*, Pose> m_poses;
	std::unordered_map<const toast::INodeOwner*, Camera> m_cameras;
};

[[nodiscard]]
auto renderPoseDeltaFor(const toast::Node& node) -> glm::mat4;

}
