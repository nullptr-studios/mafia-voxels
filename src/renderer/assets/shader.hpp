/**
 * @file shader.hpp
 * @author Xein
 * @date 17 Jul 2026
 */

#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <toast/assets/asset_type.hpp>
#include <vector>

namespace renderer {

class [[ToastAsset(
    Type("shader"), Extension(".slang"), Loader(raw), Reload(in_place), Name("Shader"), Icon("wand-sparkles"), Color("Green"),
    Category("Visual"), Chip("SHADER"), Creatable, ReadOnly
)]] VOXEL_API Shader : public assets::Asset {
public:
	explicit Shader(std::string source) : m_source(std::move(source)) { }

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "shader";
	}

	[[nodiscard]]
	auto source() const noexcept -> const std::string& {
		return m_source;
	}

	static auto load(std::vector<u8> bytes) -> std::unique_ptr<Shader>;

	static auto create() -> std::vector<u8> {
		constexpr std::string_view content = "// Toast Shader\n";
		return {content.begin(), content.end()};
	}

	void reload(std::vector<u8> bytes);

private:
	std::string m_source;
};

}
