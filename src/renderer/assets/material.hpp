/**
 * @file material.hpp
 * @author Xein
 * @date 12 Jun 2026
 */

#pragma once
#include "renderer/assets/shader.hpp"

#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <toast/assets/data.hpp>

namespace renderer {

enum class BlendMode : uint8_t {
	opaque,
	alpha,
	additive,
	multiply,
};

enum class CullMode : uint8_t {
	none,
	front,
	back,
};

struct MaterialSettings {
	BlendMode blend_mode = BlendMode::opaque;
	bool depth_test = true;
	bool depth_write = true;
	CullMode cull_mode = CullMode::back;
};

class [[ToastAsset(
    Extension(".tmat"), Loader(schema_toml), Name("Material"), Icon("eclipse"), Color("Green"), Category("Visual"), Creatable,
    Editor("generic"), Chip("MAT")
)]] VOXEL_API Material : public assets::Data {
public:
	static auto load(const toml::table& table, assets::Handle<assets::Schema> schema) -> std::unique_ptr<Material> {
		return std::make_unique<Material>(table, std::move(schema));
	}

	explicit Material(const toml::table& table, assets::Handle<assets::Schema> schema = {});
	~Material() override;

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "material";
	}

	[[nodiscard]]
	auto serialize(assets::SaveMode mode) const -> std::vector<uint8_t> override;

	void reload(const toml::table& table) override;
	void reload(std::vector<u8> bytes);

	[[nodiscard]]
	auto name() const -> std::string;

	[[nodiscard]]
	virtual auto shaders() const -> const std::vector<assets::Handle<Shader>>&;

	[[nodiscard]]
	virtual auto settings() const -> MaterialSettings;

	[[nodiscard]]
	virtual auto value(std::string_view key) const -> const assets::DataValue*;

	[[nodiscard]]
	virtual auto rootMaterial() -> Material* {
		return this;
	}

private:
	mutable std::vector<assets::Handle<Shader>> m_shader_handles;
	mutable bool m_shaders_dirty = true;
};
}
