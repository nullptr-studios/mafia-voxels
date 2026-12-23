/**
 * @file texture.hpp
 * @author Xein
 * @date 10 Jun 2026
 */

#pragma once
#include <memory>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>

namespace renderer {
class VulkanTexture;
}

namespace renderer {

enum class TextureColorSpace : u8 {
	srgb,
	linear
};
enum class TextureCompression : u8 {
	none,
	bc1,
	bc3,
	bc4,
	bc5,
	bc7,
	astc
};
enum class TextureSuperCompression : u8 {
	none,
	zstd,
	basis_lz
};
enum class TextureAddressMode : u8 {
	repeat,
	mirrored_repeat,
	clamp_to_edge,
	clamp_to_border
};
enum class TextureFilter : u8 {
	nearest,
	linear,
	trilinear
};

class [[ToastAsset(
    Extension(".ktx2"), Sources(".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd"), Loader(raw), Name("Texture"), Icon("image"),
    Color("Orange"), Category("Visual"), Thumbnail, Chip("TEX"), ReadOnly
)]] VOXEL_API Texture : public assets::Asset {
public:
	struct [[ToastStruct]] ImportSettings {
		[[Reflect, Name("Generate Mipmaps")]]
		bool generate_mipmaps = true;

		[[Reflect, Name("Color Space"), Enum("sRGB", "Linear"), Tooltip("Linear for data textures: normals, roughness, masks")]]
		TextureColorSpace color_space = TextureColorSpace::srgb;

		[[Reflect, Name("Compression"), Enum("None", "BC1", "BC3", "BC4", "BC5", "BC7", "ASTC"),
		  Tooltip("BC7 and ASTC store UASTC and the runtime transcodes it, BC1 to BC5 store ETC1S")]]
		TextureCompression compression = TextureCompression::bc7;

		[[Reflect, Name("Max Resolution"), Range(64, 16384), Tooltip("Bigger images are scaled down to fit")]]
		i32 max_resolution = 4096;

		[[Reflect, Name("Super Compression"), Enum("None", "Zstd", "BasisLZ")]]
		TextureSuperCompression super_compression = TextureSuperCompression::zstd;

		[[Reflect, Name("Filter"), Enum("Nearest", "Linear", "Trilinear")]]
		TextureFilter filter = TextureFilter::trilinear;

		[[Reflect, Name("Address U"), Enum("Repeat", "Mirrored Repeat", "Clamp To Edge", "Clamp To Border")]]
		TextureAddressMode address_u = TextureAddressMode::repeat;

		[[Reflect, Name("Address V"), Enum("Repeat", "Mirrored Repeat", "Clamp To Edge", "Clamp To Border")]]
		TextureAddressMode address_v = TextureAddressMode::repeat;

		[[Reflect, Name("Anisotropy"), Range(1.0, 16.0)]]
		f32 anisotropy = 8.0F;
	};

	static auto import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult;

	static auto thumbnail(assets::ThumbnailContext& ctx) -> bool;

	static auto load(std::vector<u8> bytes) -> std::unique_ptr<Texture> { return std::make_unique<Texture>(std::move(bytes)); }

	explicit Texture(std::vector<uint8_t> data);
	~Texture() override;

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "texture";
	}

	[[nodiscard]]
	auto gpuTexture() const -> const renderer::VulkanTexture&;

	[[nodiscard]]
	auto gpuTexture() -> renderer::VulkanTexture&;

private:
	std::unique_ptr<renderer::VulkanTexture> m_gpu_texture;
};
}
