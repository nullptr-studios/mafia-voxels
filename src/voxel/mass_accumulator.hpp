/**
 * @file mass_accumulator.hpp
 * @author dario
 * @date 08/09/2026
 * @api VOXEL_API
 */

#pragma once
#include "brick.hpp"
#include "voxel_constants.hpp"

#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <glm/glm.hpp>

namespace voxel {

inline constexpr i64 k_moment_safe_limit = i64 {1} << 62;

struct MassMoments {
	i64 mass = 0;

	i64 m_x = 0;
	i64 m_y = 0;
	i64 m_z = 0;

	i64 m_xx = 0;
	i64 m_yy = 0;
	i64 m_zz = 0;

	i64 m_xy = 0;
	i64 m_xz = 0;
	i64 m_yz = 0;

	[[nodiscard]]
	constexpr auto operator==(const MassMoments&) const noexcept -> bool = default;

	[[nodiscard]]
	constexpr auto isEmpty() const noexcept -> bool {
		return mass == 0;
	}

	constexpr void add(i32 x, i32 y, i32 z, u32 density) noexcept { accumulate(x, y, z, static_cast<i64>(density)); }

	constexpr void remove(i32 x, i32 y, i32 z, u32 density) noexcept {
		accumulate(x, y, z, -static_cast<i64>(density));
		assert(mass >= 0);
	}

	constexpr auto operator-=(const MassMoments& other) noexcept -> MassMoments& {
		mass -= other.mass;
		m_x -= other.m_x;
		m_y -= other.m_y;
		m_z -= other.m_z;
		m_xx -= other.m_xx;
		m_yy -= other.m_yy;
		m_zz -= other.m_zz;
		m_xy -= other.m_xy;
		m_xz -= other.m_xz;
		m_yz -= other.m_yz;
		assert(mass >= 0);
		return *this;
	}

	[[nodiscard]]
	constexpr auto scaled(i64 factor) const noexcept -> MassMoments {
		MassMoments out;
		out.mass = mass * factor;
		out.m_x = m_x * factor;
		out.m_y = m_y * factor;
		out.m_z = m_z * factor;
		out.m_xx = m_xx * factor;
		out.m_yy = m_yy * factor;
		out.m_zz = m_zz * factor;
		out.m_xy = m_xy * factor;
		out.m_xz = m_xz * factor;
		out.m_yz = m_yz * factor;
		out.checkHeadroom();
		return out;
	}

	constexpr auto operator+=(const MassMoments& other) noexcept -> MassMoments& {
		mass += other.mass;
		m_x += other.m_x;
		m_y += other.m_y;
		m_z += other.m_z;
		m_xx += other.m_xx;
		m_yy += other.m_yy;
		m_zz += other.m_zz;
		m_xy += other.m_xy;
		m_xz += other.m_xz;
		m_yz += other.m_yz;
		checkHeadroom();
		return *this;
	}

	[[nodiscard]]
	constexpr auto operator+(const MassMoments& other) const noexcept -> MassMoments {
		MassMoments out = *this;
		out += other;
		return out;
	}

	[[nodiscard]]
	constexpr auto shifted(i32 ox, i32 oy, i32 oz) const noexcept -> MassMoments {
		const i64 dx = ox;
		const i64 dy = oy;
		const i64 dz = oz;

		MassMoments out;
		out.mass = mass;
		out.m_x = m_x + (dx * mass);
		out.m_y = m_y + (dy * mass);
		out.m_z = m_z + (dz * mass);
		out.m_xx = m_xx + (2 * dx * m_x) + (dx * dx * mass);
		out.m_yy = m_yy + (2 * dy * m_y) + (dy * dy * mass);
		out.m_zz = m_zz + (2 * dz * m_z) + (dz * dz * mass);
		out.m_xy = m_xy + (dx * m_y) + (dy * m_x) + (dx * dy * mass);
		out.m_xz = m_xz + (dx * m_z) + (dz * m_x) + (dx * dz * mass);
		out.m_yz = m_yz + (dy * m_z) + (dz * m_y) + (dy * dz * mass);
		out.checkHeadroom();
		return out;
	}

private:
	constexpr void accumulate(i32 x, i32 y, i32 z, i64 signed_density) noexcept {
		const i64 lx = x;
		const i64 ly = y;
		const i64 lz = z;

		mass += signed_density;
		m_x += signed_density * lx;
		m_y += signed_density * ly;
		m_z += signed_density * lz;
		m_xx += signed_density * lx * lx;
		m_yy += signed_density * ly * ly;
		m_zz += signed_density * lz * lz;
		m_xy += signed_density * lx * ly;
		m_xz += signed_density * lx * lz;
		m_yz += signed_density * ly * lz;
		checkHeadroom();
	}

	constexpr void checkHeadroom() const noexcept {
		assert(m_xx < k_moment_safe_limit && m_yy < k_moment_safe_limit && m_zz < k_moment_safe_limit);
	}
};

[[nodiscard]]
constexpr auto maskMoments(const BrickOccupancy& mask) noexcept -> MassMoments {
	// slice bit index is y * 8 + x, these pick the bits whose x or y has bit k set
	constexpr std::array<u64, 3> x_bit {0xAAAAAAAAAAAAAAAAull, 0xCCCCCCCCCCCCCCCCull, 0xF0F0F0F0F0F0F0F0ull};
	constexpr std::array<u64, 3> y_bit {0xFF00FF00FF00FF00ull, 0xFFFF0000FFFF0000ull, 0xFFFFFFFF00000000ull};

	MassMoments out;
	for (u32 z = 0; z < k_brick_dim; ++z) {
		const u64 word = mask[z];
		if (word == 0ull) {
			continue;
		}
		const auto count = [word](u64 bits) { return static_cast<i64>(std::popcount(word & bits)); };
		i64 sx = 0;
		i64 sy = 0;
		i64 sxx = 0;
		i64 syy = 0;
		i64 sxy = 0;
		for (u32 j = 0; j < 3; ++j) {
			sx += count(x_bit[j]) << j;
			sy += count(y_bit[j]) << j;
			// a * b is the sum over bit pairs of 2^(j + k) when both bits are set
			for (u32 k = 0; k < 3; ++k) {
				sxx += count(x_bit[j] & x_bit[k]) << (j + k);
				syy += count(y_bit[j] & y_bit[k]) << (j + k);
				sxy += count(x_bit[j] & y_bit[k]) << (j + k);
			}
		}
		const auto n = static_cast<i64>(std::popcount(word));
		const auto lz = static_cast<i64>(z);
		out.mass += n;
		out.m_x += sx;
		out.m_y += sy;
		out.m_z += lz * n;
		out.m_xx += sxx;
		out.m_yy += syy;
		out.m_zz += lz * lz * n;
		out.m_xy += sxy;
		out.m_xz += lz * sx;
		out.m_yz += lz * sy;
	}
	return out;
}

struct MassProperties {
	f32 mass = 0.0f;

	glm::vec3 center_of_mass {0.0f};

	glm::mat3 inertia {0.0f};
};

[[nodiscard]]
inline auto resolveMass(const MassMoments& moments, f32 voxel_size = k_voxel_size) -> f32 {
	const f64 s = static_cast<f64>(voxel_size);
	return static_cast<f32>(static_cast<f64>(moments.mass) * s * s * s);
}

[[nodiscard]]
inline auto resolve(const MassMoments& moments, f32 voxel_size = k_voxel_size) -> MassProperties {
	MassProperties out;
	if (moments.mass <= 0) {
		return out;
	}

	const f64 s = voxel_size;
	const f64 s3 = s * s * s;
	const f64 s5 = s3 * s * s;

	const f64 density_sum = static_cast<f64>(moments.mass);
	const f64 total_mass = density_sum * s3;

	// sum(d * (l_a + 1/2) * (l_b + 1/2)) = m_ab + (m_a + m_b)/2 + density_sum/4
	const auto product = [&](i64 m_ab, i64 m_a, i64 m_b) {
		return static_cast<f64>(m_ab) + (0.5 * (static_cast<f64>(m_a) + static_cast<f64>(m_b))) + (0.25 * density_sum);
	};

	const f64 p_xx = product(moments.m_xx, moments.m_x, moments.m_x);
	const f64 p_yy = product(moments.m_yy, moments.m_y, moments.m_y);
	const f64 p_zz = product(moments.m_zz, moments.m_z, moments.m_z);
	const f64 p_xy = product(moments.m_xy, moments.m_x, moments.m_y);
	const f64 p_xz = product(moments.m_xz, moments.m_x, moments.m_z);
	const f64 p_yz = product(moments.m_yz, moments.m_y, moments.m_z);

	const f64 com_x = ((static_cast<f64>(moments.m_x) / density_sum) + 0.5) * s;
	const f64 com_y = ((static_cast<f64>(moments.m_y) / density_sum) + 0.5) * s;
	const f64 com_z = ((static_cast<f64>(moments.m_z) / density_sum) + 0.5) * s;

	// cube of edge s adds m * s squared / 6 to every diagonal
	const f64 self_term = total_mass * s * s / 6.0;

	f64 i_xx = (s5 * (p_yy + p_zz)) + self_term;
	f64 i_yy = (s5 * (p_xx + p_zz)) + self_term;
	f64 i_zz = (s5 * (p_xx + p_yy)) + self_term;
	f64 i_xy = -s5 * p_xy;
	f64 i_xz = -s5 * p_xz;
	f64 i_yz = -s5 * p_yz;

	i_xx -= total_mass * ((com_y * com_y) + (com_z * com_z));
	i_yy -= total_mass * ((com_x * com_x) + (com_z * com_z));
	i_zz -= total_mass * ((com_x * com_x) + (com_y * com_y));
	i_xy += total_mass * com_x * com_y;
	i_xz += total_mass * com_x * com_z;
	i_yz += total_mass * com_y * com_z;

	out.mass = static_cast<f32>(total_mass);
	out.center_of_mass = glm::vec3(static_cast<f32>(com_x), static_cast<f32>(com_y), static_cast<f32>(com_z));
	out.inertia = glm::mat3(
	    static_cast<f32>(i_xx),
	    static_cast<f32>(i_xy),
	    static_cast<f32>(i_xz),
	    static_cast<f32>(i_xy),
	    static_cast<f32>(i_yy),
	    static_cast<f32>(i_yz),
	    static_cast<f32>(i_xz),
	    static_cast<f32>(i_yz),
	    static_cast<f32>(i_zz)
	);
	return out;
}

}
