/**
 * @file mesh.hpp
 * @author Xein
 * @date 11 Jun 2026
 */

#pragma once
#include "renderer/assets/texture.hpp"

#include <glm/glm.hpp>
#include <memory>
#include <renderer/resources/vertex.hpp>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <toast/log.hpp>

namespace renderer {
class VulkanMesh;
}

namespace renderer {

namespace _detail {
inline constexpr uint16_t mesh_format_version = 7;

struct MeshFileHeader {
	std::array<uint8_t, 6> magic = {'T', 'M', 'E', 'S', 'H', '\0'};
	// default from the constant since writer and reader versions drifted once
	uint16_t version = mesh_format_version;
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
};
}

VOXEL_API void generateTangents(std::vector<renderer::Vertex>& vertices, const std::vector<uint32_t>& indices);

class [[ToastAsset(
    Extension(".tmesh"), Sources(".glb", ".gltf"), Loader(raw), Name("Mesh"), Icon("shapes"), Color("Blue"), Category("Visual"),
    Chip("MESH"), ReadOnly
)]] VOXEL_API Mesh final : public assets::Asset {
public:
	using Index = uint32_t;

	struct [[ToastStruct]] ImportSettings {
		[[Reflect, Name("Create Subfolder"), Tooltip("Puts the outputs in a folder named like the file")]]
		bool create_subfolder = true;

		[[Reflect, Name("Import Materials")]]
		bool import_materials = true;

		[[Reflect, Name("Import Textures")]]
		bool import_textures = true;

		[[Reflect, Name("Import Cameras")]]
		bool import_cameras = false;

		[[Reflect, Name("Import Lights")]]
		bool import_lights = true;

		[[Reflect, Name("Import Animations")]]
		bool import_animations = true;

		[[Reflect, Name("Generate Prefab"), Tooltip("Writes the scene of the file as a .tnode")]]
		bool generate_prefab = true;

		[[Reflect, Name("Texture Mipmaps"), Group("Textures")]]
		bool texture_generate_mipmaps = true;

		[[Reflect, Name("Texture Compression"), Enum("None", "BC1", "BC3", "BC4", "BC5", "BC7", "ASTC"), Group("Textures")]]
		TextureCompression texture_compression = TextureCompression::bc7;

		[[Reflect, Name("Texture Max Resolution"), Range(64, 16384), Group("Textures")]]
		i32 texture_max_resolution = 4096;

		[[Reflect, Name("Texture Super Compression"), Enum("None", "Zstd", "BasisLZ"), Group("Textures")]]
		TextureSuperCompression texture_super_compression = TextureSuperCompression::zstd;
	};

	static auto import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult;

	static auto load(std::vector<u8> bytes) -> std::unique_ptr<Mesh> { return std::make_unique<Mesh>(bytes); }

	explicit Mesh(const std::vector<uint8_t>& data);
	Mesh(std::string_view name, std::vector<renderer::Vertex>&& vertices, std::vector<uint32_t>&& indices);
	Mesh(
	    std::string_view name, std::vector<renderer::Vertex>&& vertices, std::vector<uint32_t>&& indices,
	    std::vector<renderer::SkinVertex>&& skin_vertices
	);
	~Mesh() override;

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "mesh";
	}

	[[nodiscard]]
	auto vertices() const -> const std::vector<renderer::Vertex>& {
		return m_vertices;
	}

	[[nodiscard]]
	auto indices() const -> const std::vector<Index>& {
		return m_indices;
	}

	[[nodiscard]]
	auto skinVertices() const -> const std::vector<renderer::SkinVertex>& {
		return m_skin_vertices;
	}

	[[nodiscard]]
	auto isSkinned() const noexcept -> bool {
		return !m_skin_vertices.empty();
	}

	[[nodiscard]]
	auto boundingSphere() const -> const glm::vec4&;

	[[nodiscard]]
	auto gpuMesh() const -> const renderer::VulkanMesh&;

	[[nodiscard]]
	auto gpuMesh() -> renderer::VulkanMesh&;

	[[nodiscard]]
	auto name() const -> const std::string& {
		return m_name;
	}

	[[nodiscard]]
	auto toBinary() const -> std::vector<uint8_t>;

private:
	std::string m_name;
	std::vector<renderer::Vertex> m_vertices;
	std::vector<Index> m_indices;
	std::vector<renderer::SkinVertex> m_skin_vertices;

	mutable std::optional<glm::vec4> m_bounding_sphere;

	std::unique_ptr<renderer::VulkanMesh> m_gpu_mesh;
};

}
