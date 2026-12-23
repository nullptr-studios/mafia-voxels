#include "ray_march.hpp"

namespace voxel {

using namespace toast;

namespace {

[[nodiscard]]
auto marchTieSlack(f32 t) -> f32 {
	return k_march_tie_epsilon * std::max(1.0f, std::abs(t));
}

}

auto marchRay(
    const gpu::PackedPool& pool, const gpu::PackedScene& scene, u32 volume, glm::vec3 origin, glm::vec3 direction, f32 t_min,
    f32 t_max, u32 max_steps
) -> RayHit {
	constexpr f32 k_infinity = std::numeric_limits<f32>::infinity();
	constexpr i32 k_coarse_voxels = static_cast<i32>(gpu::k_coarse_bricks * k_brick_dim);
	constexpr auto k_brick = static_cast<i32>(k_brick_dim);

	RayHit out;

	const gpu::VolumeRecord& record = scene.records[volume];
	const glm::uvec3 brick_dims(record.brick_dims_x, record.brick_dims_y, record.brick_dims_z);
	const glm::ivec3 dims = glm::ivec3(brick_dims) * k_brick;

	f32 t_exit = k_infinity;
	std::array<f32, 3> entry_times {-k_infinity, -k_infinity, -k_infinity};
	glm::vec3 inverse(0.0f);
	glm::vec3 step_sign(0.0f);

	for (i32 a = 0; a < 3; ++a) {
		if (direction[a] == 0.0f) {
			if (origin[a] < 0.0f || origin[a] > static_cast<f32>(dims[a])) {
				return out;
			}
			continue;
		}

		inverse[a] = 1.0f / direction[a];
		step_sign[a] = direction[a] > 0.0f ? 1.0f : -1.0f;

		const f32 t0 = (0.0f - origin[a]) * inverse[a];
		const f32 t1 = (static_cast<f32>(dims[a]) - origin[a]) * inverse[a];
		entry_times[a] = std::min(t0, t1);
		t_exit = std::min(t_exit, std::max(t0, t1));
	}

	f32 t = -k_infinity;
	i32 axis = -1;
	for (i32 a = 0; a < 3; ++a) {
		if (entry_times[a] > t) {
			t = entry_times[a];
			axis = a;
		}
	}

	u32 crossed = 0;
	if (t < t_min) {
		t = t_min;
		axis = -1;
	} else {
		for (i32 a = 0; a < 3; ++a) {
			if (entry_times[a] >= t - marchTieSlack(t)) {
				crossed |= 1u << a;
			}
		}
	}

	t_exit = std::min(t_exit, t_max);
	if (t > t_exit) {
		return out;
	}

	const auto leave = [&](glm::ivec3 cell_min, i32 size) {
		std::array<f32, 3> plane_times {k_infinity, k_infinity, k_infinity};
		f32 next = k_infinity;
		i32 next_axis = axis;
		for (i32 a = 0; a < 3; ++a) {
			if (step_sign[a] == 0.0f) {
				continue;
			}
			const f32 plane = static_cast<f32>(step_sign[a] > 0.0f ? cell_min[a] + size : cell_min[a]);
			plane_times[a] = (plane - origin[a]) * inverse[a];
			if (plane_times[a] < next) {
				next = plane_times[a];
				next_axis = a;
			}
		}

		crossed = 0;
		for (i32 a = 0; a < 3; ++a) {
			if (plane_times[a] <= next + marchTieSlack(next)) {
				crossed |= 1u << a;
			}
		}
		t = std::max(next, t);
		axis = next_axis;
	};

	for (u32 step = 0; step < max_steps; ++step) {
		out.steps = step + 1;
		if (t > t_exit) {
			return out;
		}

		const glm::vec3 position = origin + direction * t;
		glm::ivec3 voxel = glm::ivec3(glm::floor(position));
		for (i32 a = 0; a < 3; ++a) {
			if ((crossed & (1u << a)) != 0) {
				const auto plane = static_cast<i32>(std::lround(position[a]));
				voxel[a] = step_sign[a] > 0.0f ? plane : plane - 1;
			}
		}
		if (glm::any(glm::lessThan(voxel, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(voxel, dims))) {
			return out;
		}

		const glm::ivec3 coarse = voxel / k_coarse_voxels;
		if (!gpu::sampleCoarse(scene, volume, coarse)) {
			++out.coarse_steps;
			leave(coarse * k_coarse_voxels, k_coarse_voxels);
			continue;
		}

		const glm::ivec3 brick = voxel / k_brick;
		const u32 entry = scene.grids[record.grid_offset + gpu::gridIndex(brick_dims, glm::uvec3(brick))];
		const u32 tag = entry & 3u;

		if (tag == static_cast<u32>(BrickTag::empty)) {
			++out.brick_steps;
			leave(brick * k_brick, k_brick);
			continue;
		}

		if (tag == static_cast<u32>(BrickTag::uniform)) {
			out.hit = true;
			out.t = t;
			out.voxel = voxel;
			out.axis = axis;
			out.material = static_cast<u8>(entry >> k_brick_tag_bits);
			return out;
		}

		const glm::uvec3 local = glm::uvec3(voxel) & 7u;
		const u64 sub = gpu::pooledSubBrick(pool, entry >> k_brick_tag_bits, local);
		if (sub == 0) {
			++out.sub_steps;
			leave(voxel & glm::ivec3(~3), 4);
			continue;
		}
		if (((sub >> gpu::subBlockShift(local)) & gpu::k_sub_block_mask) == 0) {
			++out.sub_steps;
			leave(voxel & glm::ivec3(~1), 2);
			continue;
		}

		if (((sub >> gpu::subBrickBit(local)) & 1ull) != 0) {
			out.hit = true;
			out.t = t;
			out.voxel = voxel;
			out.axis = axis;
			out.material = gpu::sampleMaterial(pool, scene, volume, voxel);
			return out;
		}

		leave(voxel, 1);
	}

	return out;
}

}
