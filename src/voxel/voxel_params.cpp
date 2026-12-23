#include "voxel_params.hpp"

namespace voxel {

using namespace toast;

namespace {
VoxelParams* g_params = nullptr;
}

auto voxelParams() -> VoxelParams& {
	return *g_params;
}

void createVoxelParams() {
	g_params = new VoxelParams();
}

void destroyVoxelParams() {
	delete g_params;
	g_params = nullptr;
}

}
