#include "renderer/assets/shader.hpp"

namespace renderer {

auto Shader::load(std::vector<u8> bytes) -> std::unique_ptr<Shader> {
	return std::make_unique<Shader>(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

void Shader::reload(std::vector<u8> bytes) {
	m_source.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

}
