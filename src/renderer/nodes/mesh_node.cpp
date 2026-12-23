#include "mesh_node.hpp"

#include "renderer/vulkan_renderer.hpp"
#include "skeletal_node.hpp"

namespace renderer {

void MeshNode::updateInspectorMessages() {
	static const toast::NodeMessage message {
	  .severity = toast::NodeMessage::warning,
	  .id = 5,
	  .text = "MeshNode requires a Mesh to render",
	};

	if (m_mesh.hasValue()) {
		removeInspectorMessage(message);
	} else {
		addInspectorMessage(message);
	}
}

auto MeshNode::inspectorOptions(std::string_view field_name) -> std::vector<std::string> {
	std::vector<std::string> options;
	if (field_name != "m_skin_name") {
		return options;
	}
	for (toast::Box<toast::Node> cursor = parent(); cursor.exists(); cursor = cursor->parent()) {
		if (auto skeletal = cursor.as<SkeletalNode>(); skeletal.exists()) {
			if (const Skeleton* skeleton = skeletal->skeleton(); skeleton != nullptr) {
				for (const auto& skin : skeleton->skins()) {
					options.push_back(skin.name);
				}
			}
			break;
		}
	}
	return options;
}

void MeshNode::init() {
	renderer::registerMeshNodeProxy(this);
	m_registered_proxy = true;
}

void MeshNode::end() {
	if (!m_registered_proxy) {
		return;
	}

	renderer::unregisterMeshNodeProxy(this);
	m_registered_proxy = false;
}

void MeshNode::destroy() {
	end();
}

}
