/**
 * @file gltf_importer.hpp
 * @author Xein
 * @date 12 Jun 2026
 */

#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

namespace renderer {

void generateIntermediates(const std::filesystem::path& path, const std::filesystem::path& out_dir);

void jsonToTnode(const nlohmann::json& scene_json, const std::filesystem::path& out);

}
