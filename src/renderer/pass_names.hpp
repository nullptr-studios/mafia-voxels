/**
 * @file pass_names.hpp
 * @brief Names of passes that other code refers to by string.
 */

#pragma once

#include <string_view>

namespace renderer::pass_names {

/// Name reported by SsrPass::name().
inline constexpr std::string_view k_ssr = "SSR";

/// Name reported by TracedSpecularPass::name().
inline constexpr std::string_view k_traced_specular = "Traced specular";

/// Name reported by GizmoPass::name().
inline constexpr std::string_view k_gizmo = "Gizmo";

}
