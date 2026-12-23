#include "voxel_mesh.hpp"

#include "voxel_node_utils.hpp"

#include <voxel/assets/voxel_palette.hpp>

namespace voxel {

using namespace toast;

using _detail::assetOfType;
using _detail::instantiateModel;
using _detail::voxelModelOf;

auto VoxelMesh::getModel() const -> const assets::Handle<voxel::VoxelModel>& {
	return m_model;
}

void VoxelMesh::setModel(assets::Handle<voxel::VoxelModel> model) {
	m_model = std::move(model);
	markGridDirty();
}

auto VoxelMesh::getPalette() const -> const assets::Handle<voxel::VoxelPalette>& {
	return m_palette;
}

void VoxelMesh::setPalette(assets::Handle<voxel::VoxelPalette> palette) {
	m_palette = std::move(palette);
	markLandingDirty();
}

auto VoxelMesh::sourcePaletteUid() const -> u64 {
	if (m_palette.uid().data() != 0) {
		return m_palette.uid().data();
	}
	const auto* model = voxelModelOf(m_model);
	return model != nullptr ? model->paletteUid() : 0;
}

auto VoxelMesh::resolvedModel() const -> const voxel::VoxelModel* {
	return voxelModelOf(m_model);
}

auto VoxelMesh::pieceSize() -> glm::ivec3 {
	const auto* model = voxelModelOf(m_model);
	return model != nullptr ? glm::ivec3(model->brickDims()) * static_cast<i32>(voxel::k_brick_dim) : glm::ivec3(0);
}

auto VoxelMesh::prepareGrid() -> std::unique_ptr<voxel::Volume> {
	const auto* model = voxelModelOf(m_model);
	return model != nullptr ? instantiateModel(*model) : nullptr;
}

}
