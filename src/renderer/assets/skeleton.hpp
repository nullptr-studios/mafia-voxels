/**
 * @file skeleton.hpp
 * @author dario
 * @date 13 Nov 2026
 */

#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <span>
#include <string>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <vector>

namespace renderer {

namespace _detail {
inline constexpr uint32_t skeleton_format_version = 1;
}

struct BonePose {
	glm::quat rotation {1.0f, 0.0f, 0.0f, 0.0f};
	glm::vec3 translation {0.0f};
	glm::vec3 scale {1.0f};
};

struct VOXEL_API Bone {
	std::string name;
	int32_t parent = -1;
	BonePose rest;
};

struct VOXEL_API Skin {
	std::string name;
	std::string skeleton_root;
	std::vector<std::string> joints;
	std::vector<glm::mat4> inverse_bind_matrices;

	[[nodiscard]]
	auto jointMatrices(std::span<const glm::mat4> joint_world_transforms) const -> std::vector<glm::mat4>;
};

class [[ToastAsset(
    Extension(".tskel"), Loader(raw), Name("Skeleton"), Icon("bone"), Color("Purple"), Category("Visual"), Chip("SKEL"), ReadOnly
)]] VOXEL_API Skeleton : public assets::Asset {
public:
	static auto load(std::vector<u8> bytes) -> std::unique_ptr<Skeleton> { return std::make_unique<Skeleton>(bytes); }

	explicit Skeleton(std::span<const uint8_t> data);

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "skeleton";
	}

	[[nodiscard]]
	auto name() const noexcept -> const std::string& {
		return m_name;
	}

	[[nodiscard]]
	auto bones() const noexcept -> const std::vector<Bone>& {
		return m_bones;
	}

	[[nodiscard]]
	auto skins() const noexcept -> const std::vector<Skin>& {
		return m_skins;
	}

	[[nodiscard]]
	auto find(std::string_view bone_name) const -> int32_t;

	[[nodiscard]]
	auto findSkin(std::string_view skin_name) const -> const Skin*;

	[[nodiscard]]
	static auto toBinary(std::string_view name, std::span<const Bone> bones, std::span<const Skin> skins) -> std::vector<uint8_t>;

private:
	std::string m_name;
	std::vector<Bone> m_bones;
	std::vector<Skin> m_skins;
};

}
