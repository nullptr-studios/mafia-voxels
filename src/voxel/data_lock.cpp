#include "voxel/data_lock.hpp"

#include <voxel/runtime_pool.hpp>

namespace voxel {

auto voxelDataMutex() -> TOAST_LOCKABLE_BASE(std::recursive_mutex) & {
	return voxel::runtimePoolMutex();
}

}
