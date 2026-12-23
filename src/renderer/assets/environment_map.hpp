/**
 * @file environment_map.hpp
 * @author dario
 * @date 24/11/2026
 */

#pragma once
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>

namespace renderer {

class [[ToastAsset(
    Extension(".hdr"), Sources(".hdr"), Loader(raw), Name("Environment Map"), Icon("sun"), Color("Orange"), Category("Visual"),
    Thumbnail, Chip("HDRI"), ReadOnly
)]] VOXEL_API EnvironmentMap : public assets::Asset {
public:
	struct [[ToastStruct]] ImportSettings {
		[[Reflect, Name("Overwrite"), Tooltip("Replaces the map when it was already imported")]]
		bool overwrite = true;
	};

	static auto import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult;

	static auto thumbnail(assets::ThumbnailContext& ctx) -> bool;

	static auto load(std::vector<u8> /*bytes*/) -> std::unique_ptr<EnvironmentMap> { return std::make_unique<EnvironmentMap>(); }

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "environment_map";
	}
};

}
