#include "voxel/assets/detail_texture.hpp"

#include <algorithm>
#include <array>
#include <sstream>
#include <utility>

namespace voxel {

DetailTexture::DetailTexture(std::vector<DetailTextureEntry> entries) : m_entries(std::move(entries)) { }

auto DetailTexture::entries() const -> std::vector<DetailTextureEntry> {
	const std::lock_guard lock(m_mutex);
	return m_entries;
}

auto DetailTexture::layerCount() const -> u32 {
	const std::lock_guard lock(m_mutex);
	u32 highest = 1;
	for (const DetailTextureEntry& entry : m_entries) {
		highest = std::max<u32>(highest, entry.id);
	}
	return highest + 1;
}

auto DetailTexture::fromToml(const toml::table& table) -> std::unique_ptr<DetailTexture> {
	ZoneScoped;
	return std::make_unique<DetailTexture>(parseToml(table));
}

auto DetailTexture::create() -> std::vector<u8> {
	const std::string text = "# Toast Detail Texture\n";
	return {text.begin(), text.end()};
}

void DetailTexture::reload(std::vector<u8> bytes) {
	const toml::table table = toml::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
	reload(table);
}

void DetailTexture::reload(const toml::table& table) {
	ZoneScoped;
	std::vector<DetailTextureEntry> parsed = parseToml(table);
	{
		const std::lock_guard lock(m_mutex);
		m_entries = std::move(parsed);
	}
	m_revision.fetch_add(1, std::memory_order_acq_rel);
}

auto DetailTexture::parseToml(const toml::table& table) -> std::vector<DetailTextureEntry> {
	ZoneScoped;

	std::vector<DetailTextureEntry> out;
	std::array<bool, k_max_detail_textures + 1> seen {};

	const toml::array* list = table["textures"].as_array();
	if (list == nullptr) {
		return out;
	}

	for (usize i = 0; i < list->size(); ++i) {
		const toml::table* entry = (*list)[i].as_table();
		const auto fail = [&](const std::string& what) {
			return std::runtime_error("detail texture: entry " + std::to_string(i) + ": " + what);
		};
		if (entry == nullptr) {
			throw fail("is not a table");
		}

		const std::optional<i64> id = entry->get("id") != nullptr ? entry->get("id")->value<i64>() : std::nullopt;
		if (!id || *id < 1 || std::cmp_greater(*id, k_max_detail_textures)) {
			throw fail("id must be a whole number 1-255");
		}
		if (seen[static_cast<usize>(*id)]) {
			throw fail("id " + std::to_string(*id) + " appears twice");
		}
		seen[static_cast<usize>(*id)] = true;

		DetailTextureEntry parsed;
		parsed.id = static_cast<u8>(*id);
		parsed.name = entry->get("name") != nullptr ? entry->get("name")->value_or(std::string {}) : std::string {};

		const auto source_uid = [&](std::string_view key) -> u64 {
			const toml::node* node = entry->get(key);
			if (node == nullptr) {
				return 0;
			}
			const std::optional<std::string> text = node->value<std::string>();
			const u64 uid = text ? toast::UID::fromString(*text) : 0;
			if (uid == 0 && text && !text->empty()) {
				throw fail(std::string(key) + " is not a valid asset UID");
			}
			return uid;
		};
		parsed.albedo_uid = source_uid("albedo");
		parsed.roughness_uid = source_uid("roughness");
		parsed.height_uid = source_uid("height");
		out.push_back(std::move(parsed));
	}
	return out;
}

auto DetailTexture::serialize(assets::SaveMode /*mode*/) const -> std::vector<u8> {
	ZoneScoped;

	toml::array list;
	for (const DetailTextureEntry& entry : m_entries) {
		toml::table out;
		out.insert("id", static_cast<i64>(entry.id));
		out.insert("name", entry.name);
		if (entry.albedo_uid != 0) {
			out.insert("albedo", toast::UID::toString(entry.albedo_uid));
		}
		if (entry.roughness_uid != 0) {
			out.insert("roughness", toast::UID::toString(entry.roughness_uid));
		}
		if (entry.height_uid != 0) {
			out.insert("height", toast::UID::toString(entry.height_uid));
		}
		list.push_back(std::move(out));
	}

	toml::table root;
	root.insert("textures", std::move(list));

	std::ostringstream stream;
	stream << root;
	const std::string text = stream.str();
	return {text.begin(), text.end()};
}

}
