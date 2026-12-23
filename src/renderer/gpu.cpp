#include "renderer/gpu.hpp"

#include "renderer/gpu_install.hpp"

#include <atomic>

namespace renderer {

namespace {
std::atomic<IGpu*> g_gpu {nullptr};
}

auto gpu() noexcept -> IGpu* {
	return g_gpu.load(std::memory_order_acquire);
}

namespace detail {

void installGpu(IGpu* gpu) noexcept {
	g_gpu.store(gpu, std::memory_order_release);
}

}

}
