#include "renderer/settings/post_process_profile.hpp"

#include <toast/assets/assets.hpp>
#include <toast/log.hpp>

namespace renderer {

PostProcessProfile::PostProcessProfile(const toml::table& table, assets::Handle<assets::Schema> schema)
    : assets::Data(table, std::move(schema)) { }

void PostProcessProfile::onReloaded() {
	m_version.fetch_add(1, std::memory_order_relaxed);
}

void PostProcessProfile::reload(std::vector<u8> bytes) {
	try {
		reload(toml::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size())));
	} catch (const toml::parse_error& error) {
		TOAST_ERROR("Assets", "PostProcessProfile could not be reloaded: {}", error.description());
	}
}

}
