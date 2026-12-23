/**
 * @file video_textures.hpp
 * @author dario
 * @date 26 Nov 2026
 */

#pragma once

#include "renderer/fwd.hpp"

#include <cstdint>
#include <optional>
#include <utility>
#include <vulkan/vulkan.hpp>

namespace renderer {

class VideoTextures {
public:
	static void registerVideo(const Video& video);
	static void unregisterVideo(const Video& video);

	static auto view(const Video& video, uint32_t frame_index) -> std::optional<std::pair<vk::ImageView, uint64_t>>;

	static auto failed(const Video& video) -> bool;

	static void record(vk::CommandBuffer cmd, uint32_t frame_index);

	static void shutdown();

#if defined(TOAST_DEV_TOOLS)
	struct CacheStats {
		size_t budget_bytes = 0;
		size_t reserved_bytes = 0;
		size_t decoded_bytes = 0;
		uint32_t streaming_videos = 0;
		size_t streaming_bytes = 0;
	};

	static auto cacheStats() -> CacheStats;
#endif
};

}
