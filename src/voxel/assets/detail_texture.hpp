/**
 * @file detail_texture.hpp
 * @author Xein
 * @date 14 Nov 2026
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <toast/types.hpp>
#include <vector>

namespace voxel {

inline constexpr u32 k_max_detail_textures = 255;

struct DetailTextureEntry {
	u8 id = 0;

	std::string name;

	u64 albedo_uid = 0;
	u64 roughness_uid = 0;
	u64 height_uid = 0;

	[[nodiscard]]
	auto operator==(const DetailTextureEntry&) const -> bool = default;
};

class [[ToastAsset(
    Extension(".tdet"), Loader(toml), Reload(in_place), Name("Detail Texture"), Icon("layers"), Color("Orange"),
    Category("Visual"), Creatable, Editor("detail_texture"), Chip("DET")
)]] VOXEL_API DetailTexture : public assets::Asset,
                              public assets::ISaveable {
public:
	static auto load(const toml::table& table) -> std::unique_ptr<DetailTexture> { return fromToml(table); }

	static auto create() -> std::vector<u8>;

	void reload(std::vector<u8> bytes);

	explicit DetailTexture(std::vector<DetailTextureEntry> entries);

	[[nodiscard]]
	static auto fromToml(const toml::table& table) -> std::unique_ptr<DetailTexture>;

	void reload(const toml::table& table);

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "detail_texture";
	}

	[[nodiscard]]
	auto serialize(assets::SaveMode mode) const -> std::vector<u8> override;

	[[nodiscard]]
	auto entries() const -> std::vector<DetailTextureEntry>;

	[[nodiscard]]
	auto layerCount() const -> u32;

	[[nodiscard]]
	auto revision() const noexcept -> u32 {
		return m_revision.load(std::memory_order_acquire);
	}

private:
	[[nodiscard]]
	static auto parseToml(const toml::table& table) -> std::vector<DetailTextureEntry>;

	mutable std::mutex m_mutex;
	std::vector<DetailTextureEntry> m_entries;
	std::atomic<u32> m_revision {0};
};

}
