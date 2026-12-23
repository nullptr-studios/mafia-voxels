#include "renderer/assets/environment_map.hpp"
#include "renderer/assets/hdr_image.hpp"
#include "renderer/assets/texture.hpp"
#include "renderer/assets/thumbnail_util.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <ktx.h>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>

namespace renderer {

namespace {

constexpr u32 k_vk_format_rgba8_unorm = 37;
constexpr u32 k_vk_format_rgba8_srgb = 43;
constexpr u32 k_vk_format_rgba32_sfloat = 109;    // the placeholder textures are float

auto readFile(const std::filesystem::path& path) -> std::vector<u8> {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		return {};
	}
	std::vector<u8> bytes(static_cast<usize>(file.tellg()));
	file.seekg(0);
	file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	return bytes;
}

}

auto Texture::thumbnail(assets::ThumbnailContext& ctx) -> bool {
	const auto bytes = readFile(ctx.source);
	ktxTexture2* texture = nullptr;
	if (bytes.empty() ||
	    ktxTexture2_CreateFromMemory(bytes.data(), bytes.size(), KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &texture) != KTX_SUCCESS) {
		TOAST_ERROR("Assets", "thumbnail: cannot open {}", ctx.source.string());
		return false;
	}

	bool ok = false;
	if (ktxTexture2_NeedsTranscoding(texture) && ktxTexture2_TranscodeBasis(texture, KTX_TTF_RGBA32, 0) != KTX_SUCCESS) {
		TOAST_ERROR("Assets", "thumbnail: cannot transcode {}", ctx.source.string());
	} else if (texture->vkFormat == k_vk_format_rgba32_sfloat) {
		ktx_size_t offset = 0;
		if (ktxTexture2_GetImageOffset(texture, 0, 0, 0, &offset) == KTX_SUCCESS) {
			const auto* floats = reinterpret_cast<const f32*>(ktxTexture_GetData(ktxTexture(texture)) + offset);
			const usize count = static_cast<usize>(texture->baseWidth) * texture->baseHeight;
			std::vector<u8> pixels(count * 4);
			for (usize i = 0; i < count * 4; ++i) {
				pixels[i] = static_cast<u8>(std::clamp(floats[i], 0.0F, 1.0F) * 255.0F + 0.5F);
			}
			ctx.rgba = fitIntoSquare(pixels, texture->baseWidth, texture->baseHeight, ctx.size);
			ok = true;
		}
	} else if (texture->vkFormat != k_vk_format_rgba8_unorm && texture->vkFormat != k_vk_format_rgba8_srgb) {
		TOAST_ERROR("Assets", "thumbnail: {} is not RGBA8 (vkFormat {})", ctx.source.string(), texture->vkFormat);
	} else if (ktx_size_t offset = 0; ktxTexture2_GetImageOffset(texture, 0, 0, 0, &offset) == KTX_SUCCESS) {
		const u8* base = ktxTexture_GetData(ktxTexture(texture)) + offset;
		const std::vector<u8> pixels(base, base + static_cast<usize>(texture->baseWidth) * texture->baseHeight * 4);
		ctx.rgba = fitIntoSquare(pixels, texture->baseWidth, texture->baseHeight, ctx.size);
		ok = true;
	}
	ktxTexture_Destroy(ktxTexture(texture));
	return ok;
}

auto EnvironmentMap::thumbnail(assets::ThumbnailContext& ctx) -> bool {
	const auto bytes = readFile(ctx.source);
	const HdrImage image = decodeHdr(bytes);
	if (!image.valid()) {
		return false;
	}
	std::vector<u8> pixels(static_cast<usize>(image.width) * image.height * 4);
	for (usize i = 0; i < static_cast<usize>(image.width) * image.height; ++i) {
		for (usize channel = 0; channel < 3; ++channel) {
			const f32 value = image.pixels[i * 4 + channel];
			const f32 mapped = value / (1.0F + value);
			pixels[i * 4 + channel] = static_cast<u8>(std::clamp(std::pow(mapped, 1.0F / 2.2F), 0.0F, 1.0F) * 255.0F + 0.5F);
		}
		pixels[i * 4 + 3] = 255;
	}
	ctx.rgba = fitIntoSquare(pixels, image.width, image.height, ctx.size);
	return true;
}

}
