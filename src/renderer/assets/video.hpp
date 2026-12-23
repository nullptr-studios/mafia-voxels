/**
 * @file video.hpp
 * @author dario
 * @date 26 Nov 2026
 */

#pragma once
#include <memory>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <vector>

namespace renderer {

class [[ToastAsset(
    Extension(".webm"), Sources(".mp4", ".mkv"), Loader(raw), Name("Video"), Icon("film"), Color("Orange"), Category("Visual"),
    Chip("VID"), ReadOnly
)]] VOXEL_API Video : public assets::Asset {
public:
	static auto load(std::vector<u8> bytes) -> std::unique_ptr<Video> { return std::make_unique<Video>(std::move(bytes)); }

	explicit Video(std::vector<uint8_t> data);
	~Video() override;

	Video(const Video&) = delete;
	auto operator=(const Video&) -> Video& = delete;

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "video";
	}

	[[nodiscard]]
	auto bytes() const noexcept -> const std::shared_ptr<const std::vector<uint8_t>>& {
		return m_bytes;
	}

private:
	std::shared_ptr<const std::vector<uint8_t>> m_bytes;
};

}
