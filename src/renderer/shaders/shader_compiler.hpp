/**
 * @file shader_compiler.hpp
 * @author dario
 * @date 17/05/2026
 */

#pragma once

#include "renderer/shaders/shader_reflection.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <toast/uid.hpp>
#include <vector>

namespace renderer {

struct CompiledShaderCode {
	std::vector<std::byte> spirv;
	ShaderReflection reflection;
	std::vector<std::string> dependencies;
};

enum class RayTracingMode : uint8_t {
	automatic,
	on,
	off,
};

class ShaderCompiler {
public:
	static void setRayTracingMode(RayTracingMode mode);

	[[nodiscard]]
	static auto rayTracingMode() -> RayTracingMode;

	static auto compile(toast::UID uid, std::string_view source, std::string_view source_uri) -> CompiledShaderCode;

	static void setRayQueryAvailable(bool available);

	[[nodiscard]]
	static auto isRayQueryAvailable() -> bool;

	static void setTraceRayQuery(bool enabled);

	[[nodiscard]]
	static auto traceRayQuery() -> bool;

	static void setFullOptimization(bool enabled);

	static void setMaxParallelCompiles(size_t count);

	[[nodiscard]]
	static auto featureHash() -> uint64_t;
};

}
