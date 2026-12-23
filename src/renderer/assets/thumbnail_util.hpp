/**
 * @file thumbnail_util.hpp
 * @author Xein
 * @date 7 Dec 2026
 */

#pragma once

#include <algorithm>
#include <stb_image_resize2.h>
#include <toast/types.hpp>
#include <vector>

namespace renderer {

inline auto fitIntoSquare(const std::vector<u8>& pixels, u32 width, u32 height, u32 size) -> std::vector<u8> {
	std::vector<u8> out(static_cast<usize>(size) * size * 4, 0);
	if (width == 0 || height == 0 || size == 0) {
		return out;
	}
	const f32 scale = static_cast<f32>(size) / static_cast<f32>(std::max(width, height));
	const u32 fitted_width = std::max(1U, static_cast<u32>(static_cast<f32>(width) * scale));
	const u32 fitted_height = std::max(1U, static_cast<u32>(static_cast<f32>(height) * scale));
	std::vector<u8> fitted(static_cast<usize>(fitted_width) * fitted_height * 4);
	stbir_resize_uint8_linear(
	    pixels.data(),
	    static_cast<int>(width),
	    static_cast<int>(height),
	    0,
	    fitted.data(),
	    static_cast<int>(fitted_width),
	    static_cast<int>(fitted_height),
	    0,
	    STBIR_RGBA
	);
	const u32 x0 = (size - fitted_width) / 2;
	const u32 y0 = (size - fitted_height) / 2;
	for (u32 y = 0; y < fitted_height; ++y) {
		std::copy_n(
		    fitted.data() + static_cast<usize>(y) * fitted_width * 4,
		    static_cast<usize>(fitted_width) * 4,
		    out.data() + ((static_cast<usize>(y0) + y) * size + x0) * 4
		);
	}
	return out;
}

}
