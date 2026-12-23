/**
 * @file material_instance.hpp
 * @author Xein
 * @date 17 Jul 2026
 */

#pragma once
#include "renderer/assets/material.hpp"

#include <string>
#include <toast/assets/asset_type.hpp>
#include <unordered_map>

namespace renderer {

class [[ToastAsset(
    Extension(".tmi"), Loader(schema_toml), Name("Material Instance"), Icon("eclipse"), Color("Green"), Category("Visual"),
    Creatable, Editor("generic"), Chip("INST")
)]] VOXEL_API MaterialInstance : public Material {
public:
	static auto load(const toml::table& table, assets::Handle<assets::Schema> schema) -> std::unique_ptr<MaterialInstance> {
		return std::make_unique<MaterialInstance>(table, std::move(schema));
	}

	explicit MaterialInstance(const toml::table& table, assets::Handle<assets::Schema> schema = {});
	~MaterialInstance() override;

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "material_instance";
	}

	[[nodiscard]]
	auto serialize(assets::SaveMode mode) const -> std::vector<uint8_t> override;

	void reload(const toml::table& table) override;
	void reload(std::vector<u8> bytes);

	[[nodiscard]]
	auto parent() const -> const assets::Handle<Material>&;

	[[nodiscard]]
	auto shaders() const -> const std::vector<assets::Handle<Shader>>& override;

	[[nodiscard]]
	auto settings() const -> MaterialSettings override;

	[[nodiscard]]
	auto value(std::string_view key) const -> const assets::DataValue* override;

	[[nodiscard]]
	auto rootMaterial() -> Material* override;

private:
	auto parentMaterial() const -> Material*;

	[[nodiscard]]
	auto deltaRoot() const -> assets::DataValue;

	mutable assets::Handle<Material> m_parent;
	mutable bool m_parent_dirty = true;
	mutable std::unordered_map<std::string, assets::DataValue> m_merged_objects;
};

}
