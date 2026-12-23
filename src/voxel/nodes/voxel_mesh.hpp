/**
 * @file voxel_mesh.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once

#include "voxel_piece.hpp"

#include <toast/types.hpp>

namespace voxel {
class VoxelPalette;
}

namespace voxel {

class [[ToastNode, Icon("MeshItem")]] VOXEL_API VoxelMesh : public VoxelPiece {
public:
	[[nodiscard, Reflect]]
	auto getModel() const -> const assets::Handle<voxel::VoxelModel>&;

	[[Reflect]]
	void setModel(assets::Handle<voxel::VoxelModel> model);

	[[nodiscard, Reflect]]
	auto getPalette() const -> const assets::Handle<voxel::VoxelPalette>&;

	[[Reflect]]
	void setPalette(assets::Handle<voxel::VoxelPalette> palette);

	[[nodiscard]]
	auto sourcePaletteUid() const -> u64 override;

	[[nodiscard]]
	auto resolvedModel() const -> const voxel::VoxelModel*;

protected:
	auto prepareGrid() -> std::unique_ptr<voxel::Volume> override;
	auto pieceSize() -> glm::ivec3 override;

	[[Reflect, Name("Model")]]
	assets::Handle<voxel::VoxelModel> m_model;

	[[Reflect, Name("Palette Override")]]
	assets::Handle<voxel::VoxelPalette> m_palette;
};

}
