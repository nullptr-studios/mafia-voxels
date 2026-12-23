#include "renderer/node_aliases.hpp"

#include <array>
#include <string>
#include <toast/reflect/reflect_node.hpp>

namespace renderer {

namespace {

constexpr std::array k_renamed_nodes = {
  "Camera",
  "MeshNode",
  "Light",
  "AmbientLight",
  "DirectionalLight",
  "PointLight",
  "Spotlight",
  "ReflectionProbe",
  "IrradianceVolume",
  "FogVolume",
  "PostProcessVolume",
  "SkeletalNode",
  "AnimationPlayer",
  "BoneAttachment",
  "CameraController",
};

}

void registerNodeAliases() {
	for (const char* name : k_renamed_nodes) {
		toast::NodeRegistry::registerAlias(std::string("toast::") + name, std::string("renderer::") + name);
	}
}

}
