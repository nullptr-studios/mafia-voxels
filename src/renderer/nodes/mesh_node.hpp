/**
 * @file mesh_node.hpp
 * @author Xein
 * @date 22 Jun 2026
 */

#pragma once
#include "renderer/assets/animation.hpp"
#include "renderer/fwd.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <toast/assets/assets.hpp>
#include <toast/world/node_3d.hpp>

namespace assets {
class Mesh;
class Material;
}

namespace renderer {
class [[ToastNode, Icon("MeshItem")]] VOXEL_API MeshNode : public toast::Node3D {
public:
	MeshNode() = default;

	MeshNode(assets::Handle<Mesh> mesh) : m_mesh(std::move(mesh)) { }

	MeshNode(assets::Handle<Mesh> mesh, assets::Handle<Material> material)
	    : m_mesh(std::move(mesh)),
	      m_material(std::move(material)) { }

	auto worldTransformForRender() -> const glm::mat4& { return getWorldTransform(); }

	[[nodiscard]]
	auto getMesh() const -> const assets::Handle<Mesh>& {
		return m_mesh;
	}

	[[nodiscard]]
	auto getMesh() -> assets::Handle<Mesh>& {
		return m_mesh;
	}

	[[nodiscard]]
	auto getMaterial() const -> const assets::Handle<Material>& {
		return m_material;
	}

	[[nodiscard]]
	auto getMaterial() -> assets::Handle<Material>& {
		return m_material;
	}

	[[nodiscard]]
	auto getSkinName() const -> const std::string& {
		return m_skin_name;
	}

private:
	void updateInspectorMessages() override;
	auto inspectorOptions(std::string_view field_name) -> std::vector<std::string> override;
	void init();
	void end();
	void destroy();

	[[Reflect]]
	assets::Handle<Mesh> m_mesh;

	[[Reflect]]
	assets::Handle<Material> m_material;

	[[Reflect, Name("Skin Name"), Options]]
	std::string m_skin_name;

	bool m_registered_proxy = false;
};
}
