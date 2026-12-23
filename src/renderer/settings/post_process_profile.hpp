/**
 * @file post_process_profile.hpp
 * @author dario
 * @date 24/11/2026
 */

#pragma once

#include <atomic>
#include <toast/assets/assets.hpp>
#include <toast/assets/data.hpp>

namespace renderer {

class [[ToastAsset(
    Extension(".tpp"), Loader(schema_toml), Schema("core://Mafia Voxels/schemas/post_process.schema.json"), Reload(in_place),
    Name("Post Process Profile"), Icon("sun"), Color("Orange"), Category("Visual"), Creatable, Editor("generic"), Chip("POST")
)]] VOXEL_API PostProcessProfile : public assets::Data {
public:
	static auto load(const toml::table& table, assets::Handle<assets::Schema> schema) -> std::unique_ptr<PostProcessProfile> {
		return std::make_unique<PostProcessProfile>(table, std::move(schema));
	}

	explicit PostProcessProfile(const toml::table& table, assets::Handle<assets::Schema> schema = {});

	using assets::Data::reload;
	void reload(std::vector<u8> bytes);

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "post_process_profile";
	}

	[[nodiscard]]
	auto version() const noexcept -> u32 {
		return m_version.load(std::memory_order_relaxed);
	}

protected:
	void onReloaded() override;

private:
	std::atomic<u32> m_version {0};
};

}
