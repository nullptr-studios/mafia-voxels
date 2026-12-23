#include "renderer/assets/texture.hpp"

#include <algorithm>
#include <bit>
#include <fstream>
#include <ktx.h>
#include <memory>
#include <stb_image.h>
#include <stb_image_resize2.h>
#include <thread>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>

namespace renderer {

namespace {

constexpr u32 k_vk_format_rgba8_unorm = 37;
constexpr u32 k_vk_format_rgba8_srgb = 43;

struct KtxDeleter {
	void operator()(ktxTexture2* texture) const noexcept {
		if (texture != nullptr) {
			ktxTexture_Destroy(ktxTexture(texture));
		}
	}
};

using KtxPtr = std::unique_ptr<ktxTexture2, KtxDeleter>;

auto readFile(const std::filesystem::path& path) -> std::vector<u8> {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		return {};
	}
	const auto size = static_cast<usize>(file.tellg());
	std::vector<u8> bytes(size);
	file.seekg(0);
	file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
	return bytes;
}

struct Level {
	u32 width = 0;
	u32 height = 0;
	std::vector<u8> pixels;
};

auto resize(const Level& from, u32 width, u32 height, bool srgb) -> Level {
	Level to {width, height, std::vector<u8>(static_cast<usize>(width) * height * 4)};
	const auto layout = STBIR_RGBA;
	if (srgb) {
		stbir_resize_uint8_srgb(
		    from.pixels.data(),
		    static_cast<int>(from.width),
		    static_cast<int>(from.height),
		    0,
		    to.pixels.data(),
		    static_cast<int>(width),
		    static_cast<int>(height),
		    0,
		    layout
		);
	} else {
		stbir_resize_uint8_linear(
		    from.pixels.data(),
		    static_cast<int>(from.width),
		    static_cast<int>(from.height),
		    0,
		    to.pixels.data(),
		    static_cast<int>(width),
		    static_cast<int>(height),
		    0,
		    layout
		);
	}
	return to;
}

}

auto Texture::import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult {
	ctx.report(0.0F, "Reading " + ctx.source.filename().string());
	const auto bytes = readFile(ctx.source);
	if (bytes.empty()) {
		return assets::ImportResult::failure("cannot read " + ctx.source.string());
	}

	int width = 0;
	int height = 0;
	int channels = 0;
	stbi_uc* decoded = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 4);
	if (decoded == nullptr) {
		return assets::ImportResult::failure(
		    std::string("cannot decode ") + ctx.source.string() + ": " +
		    (stbi_failure_reason() != nullptr ? stbi_failure_reason() : "unknown")
		);
	}
	Level base {
	  static_cast<u32>(width), static_cast<u32>(height), std::vector<u8>(decoded, decoded + static_cast<usize>(width) * height * 4)
	};
	stbi_image_free(decoded);

	const bool srgb = settings.color_space == TextureColorSpace::srgb;

	const u32 max_size = static_cast<u32>(std::clamp(settings.max_resolution, 1, 16384));
	if (base.width > max_size || base.height > max_size) {
		const f32 scale = static_cast<f32>(max_size) / static_cast<f32>(std::max(base.width, base.height));
		ctx.report(0.15F, "Scaling to " + std::to_string(max_size) + "px");
		base = resize(
		    base,
		    std::max(1U, static_cast<u32>(static_cast<f32>(base.width) * scale)),
		    std::max(1U, static_cast<u32>(static_cast<f32>(base.height) * scale)),
		    srgb
		);
	}

	std::vector<Level> levels;
	levels.push_back(std::move(base));
	if (settings.generate_mipmaps) {
		ctx.report(0.3F, "Building mipmaps");
		while (levels.back().width > 1 || levels.back().height > 1) {
			const Level& previous = levels.back();
			levels.push_back(resize(previous, std::max(1U, previous.width / 2), std::max(1U, previous.height / 2), srgb));
		}
	}

	ktxTextureCreateInfo info {};
	info.vkFormat = srgb ? k_vk_format_rgba8_srgb : k_vk_format_rgba8_unorm;
	info.baseWidth = levels.front().width;
	info.baseHeight = levels.front().height;
	info.baseDepth = 1;
	info.numDimensions = 2;
	info.numLevels = static_cast<ktx_uint32_t>(levels.size());
	info.numLayers = 1;
	info.numFaces = 1;
	info.isArray = KTX_FALSE;
	info.generateMipmaps = KTX_FALSE;

	ktxTexture2* raw = nullptr;
	if (const auto result = ktxTexture2_Create(&info, KTX_TEXTURE_CREATE_ALLOC_STORAGE, &raw); result != KTX_SUCCESS) {
		return assets::ImportResult::failure(std::string("libktx cannot create the texture: ") + ktxErrorString(result));
	}
	KtxPtr texture(raw);

	for (usize level = 0; level < levels.size(); ++level) {
		const auto& pixels = levels[level].pixels;
		if (const auto result = ktxTexture_SetImageFromMemory(
		        ktxTexture(texture.get()), static_cast<ktx_uint32_t>(level), 0, 0, pixels.data(), pixels.size()
		    );
		    result != KTX_SUCCESS) {
			return assets::ImportResult::failure(
			    std::string("libktx cannot take level ") + std::to_string(level) + ": " + ktxErrorString(result)
			);
		}
	}

	bool etc1s = false;
	if (settings.compression != TextureCompression::none) {
		ctx.report(0.6F, "Compressing");
		ktxBasisParams params {};
		params.structSize = sizeof(params);
		params.threadCount = std::max(1U, std::thread::hardware_concurrency());
		params.qualityLevel = 128;
		params.normalMap = KTX_FALSE;
		etc1s = settings.compression == TextureCompression::bc1 || settings.compression == TextureCompression::bc3 ||
		        settings.compression == TextureCompression::bc4 || settings.compression == TextureCompression::bc5;
		params.uastc = etc1s ? KTX_FALSE : KTX_TRUE;
		params.uastcFlags = KTX_PACK_UASTC_LEVEL_DEFAULT;
		if (const auto result = ktxTexture2_CompressBasisEx(texture.get(), &params); result != KTX_SUCCESS) {
			return assets::ImportResult::failure(std::string("libktx cannot compress the texture: ") + ktxErrorString(result));
		}
	}

	if (settings.super_compression == TextureSuperCompression::zstd && !etc1s) {
		if (const auto result = ktxTexture2_DeflateZstd(texture.get(), 5); result != KTX_SUCCESS && result != KTX_INVALID_OPERATION) {
			TOAST_WARN("Assets", "zstd of {} failed: {}", ctx.source.filename().string(), ktxErrorString(result));
		}
	}

	std::error_code ec;
	std::filesystem::create_directories(ctx.dest_dir, ec);
	const auto dest = ctx.dest_dir / (ctx.source.stem().string() + ".ktx2");
	ctx.report(0.9F, "Writing " + dest.filename().string());
	if (const auto result = ktxTexture_WriteToNamedFile(ktxTexture(texture.get()), dest.string().c_str()); result != KTX_SUCCESS) {
		return assets::ImportResult::failure("cannot write " + dest.string() + ": " + ktxErrorString(result));
	}

	ctx.wrote(dest, "texture");
	ctx.report(1.0F, "Done");
	return assets::ImportResult::success();
}

}
