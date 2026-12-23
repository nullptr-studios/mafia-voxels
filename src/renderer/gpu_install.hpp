/**
 * @file gpu_install.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

namespace renderer {

class IGpu;

namespace detail {

void installGpu(IGpu* gpu) noexcept;

}

}
