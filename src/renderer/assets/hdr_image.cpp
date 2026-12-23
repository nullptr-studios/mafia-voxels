#include "renderer/assets/hdr_image.hpp"

#include <stb_image.h>
#include <toast/log.hpp>
#include <tracy/Tracy.hpp>

namespace renderer {

auto decodeHdr(std::span<const uint8_t> bytes) -> HdrImage {
	ZoneScoped;
	HdrImage image;
	if (bytes.empty()) {
		return image;
	}

	int width = 0;
	int height = 0;
	int channels = 0;

	// four channels needed see HdrImage
	float* decoded = stbi_loadf_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 4);

	if (decoded == nullptr) {
		TOAST_ERROR("Assets", "HDR decode failed: {}", stbi_failure_reason() != nullptr ? stbi_failure_reason() : "unknown");
		return image;
	}

	if (width <= 0 || height <= 0) {
		stbi_image_free(decoded);
		return image;
	}

	image.width = static_cast<uint32_t>(width);
	image.height = static_cast<uint32_t>(height);

	const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
	image.pixels.assign(decoded, decoded + count);
	stbi_image_free(decoded);

	return image;
}

}
