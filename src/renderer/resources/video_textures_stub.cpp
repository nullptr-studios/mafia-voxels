#if !defined(RENDERER_VIDEO)

#include "renderer/resources/video_textures.hpp"

namespace renderer {

void VideoTextures::registerVideo(const Video&) { }

void VideoTextures::unregisterVideo(const Video&) { }

auto VideoTextures::view(const Video&, uint32_t) -> std::optional<std::pair<vk::ImageView, uint64_t>> {
	return std::nullopt;
}

auto VideoTextures::failed(const Video&) -> bool {
	return true;
}

void VideoTextures::record(vk::CommandBuffer, uint32_t) { }

void VideoTextures::shutdown() { }

#if defined(TOAST_DEV_TOOLS)
auto VideoTextures::cacheStats() -> CacheStats {
	return {};
}
#endif

}

#endif
