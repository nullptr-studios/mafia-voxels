/**
 * @file bone_attachment.hpp
 * @author dario
 * @date 9 Nov 2026
 */

#pragma once
#include "renderer/fwd.hpp"

#include <string>
#include <toast/world/node_3d.hpp>

namespace assets {
struct Skeleton;
}

namespace renderer {

class [[ToastNode, Icon("BoneAttachment")]] VOXEL_API BoneAttachment : public toast::Node3D {
	friend class SkeletalNode;

public:
	BoneAttachment() = default;

	[[nodiscard]]
	auto bone() const noexcept -> const std::string& {
		return m_bone;
	}

	void bone(std::string name) {
		m_bone = std::move(name);
		m_resolved_skeleton = nullptr;
	}

private:
	void updateInspectorMessages() override;
	auto inspectorOptions(std::string_view field_name) -> std::vector<std::string> override;

	[[Reflect, Name("Bone"), Options]]
	std::string m_bone;

	[[Reflect, Name("Inherit Scale")]]
	bool m_inherit_scale = false;

	const Skeleton* m_resolved_skeleton = nullptr;
	std::string m_resolved_name;
	int32_t m_bone_index = -1;
};

}
