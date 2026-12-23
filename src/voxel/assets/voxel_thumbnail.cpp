#include "voxel/assets/voxel_model.hpp"
#include "voxel/assets/voxel_palette.hpp"

#include <fstream>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>
#include <voxel/voxel_constants.hpp>
#include <voxel/voxel_params.hpp>

namespace {

using voxel::k_brick_dim;
using voxel::k_empty_palette_index;
using voxel::Palette;

struct RgbaF {
	f32 r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
};

[[nodiscard]]
auto voxThumbReadFile(const std::filesystem::path& path) -> std::vector<u8> {
	std::ifstream file(path, std::ios::binary);
	if (!file) {
		return {};
	}
	return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

struct VoxThumbGrid {
	glm::uvec3 dims {0};    // in voxels
	std::vector<u8> materials;

	[[nodiscard]]
	auto at(i32 x, i32 y, i32 z) const noexcept -> u8 {
		if (x < 0 || y < 0 || z < 0 || std::cmp_greater_equal(x, dims.x) || std::cmp_greater_equal(y, dims.y) ||
		    std::cmp_greater_equal(z, dims.z)) {
			return k_empty_palette_index;
		}
		return materials[static_cast<usize>(x) + (static_cast<usize>(y) * dims.x) + (static_cast<usize>(z) * dims.x * dims.y)];
	}
};

[[nodiscard]]
auto voxThumbBuildGrid(const voxel::VoxelModel& model) -> VoxThumbGrid {
	VoxThumbGrid grid;
	grid.dims = model.brickDims() * k_brick_dim;
	grid.materials.resize(static_cast<usize>(grid.dims.x) * grid.dims.y * grid.dims.z);

	usize i = 0;
	for (u32 z = 0; z < grid.dims.z; ++z) {
		for (u32 y = 0; y < grid.dims.y; ++y) {
			for (u32 x = 0; x < grid.dims.x; ++x, ++i) {
				grid.materials[i] = model.materialAt(glm::uvec3(x, y, z));
			}
		}
	}
	return grid;
}

[[nodiscard]]
auto voxThumbCenterOfMass(const VoxThumbGrid& grid) -> std::optional<glm::vec3> {
	glm::dvec3 sum(0.0);
	u64 count = 0;
	for (u32 z = 0; z < grid.dims.z; ++z) {
		for (u32 y = 0; y < grid.dims.y; ++y) {
			for (u32 x = 0; x < grid.dims.x; ++x) {
				if (grid.at(static_cast<i32>(x), static_cast<i32>(y), static_cast<i32>(z)) != k_empty_palette_index) {
					sum += glm::dvec3(x + 0.5, y + 0.5, z + 0.5);
					++count;
				}
			}
		}
	}
	if (count == 0) {
		return std::nullopt;
	}
	return glm::vec3(sum / static_cast<f64>(count));
}

[[nodiscard]]
auto voxThumbAlbedo(const Palette& palette, u8 index) -> glm::vec3 {
	const voxel::PaletteEntry& entry = palette.entries[index];
	return glm::vec3(entry.albedo_r, entry.albedo_g, entry.albedo_b) / 255.0f;
}

[[nodiscard]]
auto voxThumbShade(glm::vec3 albedo, glm::vec3 normal) -> glm::vec3 {
	const glm::vec3 k_light_dir = glm::vec3(-0.4f, -0.55f, 0.73f);
	constexpr f32 k_ambient = 0.45f;
	constexpr f32 k_diffuse = 0.55f;
	const f32 n_dot_l = std::max(0.0f, glm::dot(normal, k_light_dir));
	return albedo * (k_ambient + (k_diffuse * n_dot_l));
}

struct VoxThumbCamera {
	glm::vec3 origin_center {0.0f};
	glm::vec3 right {1.0f, 0.0f, 0.0f};
	glm::vec3 up {0.0f, 0.0f, 1.0f};
	glm::vec3 forward {0.0f, 1.0f, 0.0f};
	f32 half_extent = 1.0f;
};

[[nodiscard]]
auto voxThumbBuildCamera(const VoxThumbGrid& grid, glm::vec3 center_of_mass) -> VoxThumbCamera {
	VoxThumbCamera cam;

	const f32 k_yaw = glm::radians(45.0f);
	const f32 k_pitch = glm::radians(30.0f);
	const glm::vec3 forward =
	    glm::normalize(glm::vec3(std::cos(k_yaw) * std::cos(k_pitch), std::sin(k_yaw) * std::cos(k_pitch), -std::sin(k_pitch)));

	cam.forward = forward;
	cam.right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 0.0f, 1.0f)));
	cam.up = glm::normalize(glm::cross(cam.right, forward));
	cam.origin_center = center_of_mass;

	f32 max_extent = 0.001f;
	for (int corner = 0; corner < 8; ++corner) {
		const glm::vec3 p(
		    (corner & 1) != 0 ? static_cast<f32>(grid.dims.x) : 0.0f,
		    (corner & 2) != 0 ? static_cast<f32>(grid.dims.y) : 0.0f,
		    (corner & 4) != 0 ? static_cast<f32>(grid.dims.z) : 0.0f
		);
		const glm::vec3 rel = p - center_of_mass;
		max_extent = std::max(max_extent, std::abs(glm::dot(rel, cam.right)));
		max_extent = std::max(max_extent, std::abs(glm::dot(rel, cam.up)));
	}
	cam.half_extent = max_extent * 1.05f;
	return cam;
}

struct VoxThumbHit {
	u8 material = k_empty_palette_index;
	glm::vec3 normal {0.0f};
};

[[nodiscard]]
auto voxThumbRaycast(const VoxThumbGrid& grid, glm::vec3 origin, glm::vec3 dir) -> VoxThumbHit {
	const glm::vec3 bounds_min(0.0f);
	const glm::vec3 bounds_max(grid.dims);

	f32 t_enter = 0.0f;
	f32 t_exit = std::numeric_limits<f32>::max();
	for (int axis = 0; axis < 3; ++axis) {
		const f32 d = dir[axis];
		const f32 o = origin[axis];
		if (std::abs(d) < 1e-8f) {
			if (o < bounds_min[axis] || o > bounds_max[axis]) {
				return {};
			}
			continue;
		}
		f32 t0 = (bounds_min[axis] - o) / d;
		f32 t1 = (bounds_max[axis] - o) / d;
		if (t0 > t1) {
			std::swap(t0, t1);
		}
		t_enter = std::max(t_enter, t0);
		t_exit = std::min(t_exit, t1);
	}
	if (t_enter > t_exit) {
		return {};
	}

	glm::vec3 pos = origin + (dir * (t_enter + 1e-4f));
	glm::ivec3 cell(std::floor(pos.x), std::floor(pos.y), std::floor(pos.z));
	cell = glm::clamp(cell, glm::ivec3(0), glm::ivec3(grid.dims) - 1);

	glm::ivec3 step;
	glm::vec3 t_delta;
	glm::vec3 t_max;
	for (int axis = 0; axis < 3; ++axis) {
		if (dir[axis] > 0.0f) {
			step[axis] = 1;
			t_delta[axis] = 1.0f / dir[axis];
			t_max[axis] = ((static_cast<f32>(cell[axis]) + 1.0f) - origin[axis]) / dir[axis];
		} else if (dir[axis] < 0.0f) {
			step[axis] = -1;
			t_delta[axis] = -1.0f / dir[axis];
			t_max[axis] = (static_cast<f32>(cell[axis]) - origin[axis]) / dir[axis];
		} else {
			step[axis] = 0;
			t_delta[axis] = std::numeric_limits<f32>::max();
			t_max[axis] = std::numeric_limits<f32>::max();
		}
	}

	glm::vec3 last_normal(0.0f);
	const int max_steps = static_cast<int>(grid.dims.x + grid.dims.y + grid.dims.z) + 4;
	for (int i = 0; i < max_steps; ++i) {
		const u8 mat = grid.at(cell.x, cell.y, cell.z);
		if (mat != k_empty_palette_index) {
			return {mat, last_normal};
		}

		if (t_max.x < t_max.y && t_max.x < t_max.z) {
			cell.x += step.x;
			t_max.x += t_delta.x;
			last_normal = glm::vec3(static_cast<f32>(-step.x), 0.0f, 0.0f);
		} else if (t_max.y < t_max.z) {
			cell.y += step.y;
			t_max.y += t_delta.y;
			last_normal = glm::vec3(0.0f, static_cast<f32>(-step.y), 0.0f);
		} else {
			cell.z += step.z;
			t_max.z += t_delta.z;
			last_normal = glm::vec3(0.0f, 0.0f, static_cast<f32>(-step.z));
		}

		if (cell.x < 0 || cell.y < 0 || cell.z < 0 || std::cmp_greater_equal(cell.x, grid.dims.x) ||
		    std::cmp_greater_equal(cell.y, grid.dims.y) || std::cmp_greater_equal(cell.z, grid.dims.z)) {
			break;
		}
	}
	return {};
}

}

namespace voxel {

auto VoxelModel::thumbnail(assets::ThumbnailContext& ctx) -> bool {
	const u32 thumb_size = ctx.size;
	ctx.rgba.assign(static_cast<usize>(thumb_size) * thumb_size * 4, u8 {0});
	u8* dst = ctx.rgba.data();

	ZoneScoped;
	try {
		const std::vector<u8> bytes = voxThumbReadFile(ctx.source);
		if (bytes.empty()) {
			TOAST_ERROR("Voxel", "thumbnail: could not open '{}'", ctx.source.string());
			return false;
		}
		const voxel::VoxelModel model(bytes);
		const VoxThumbGrid grid = voxThumbBuildGrid(model);

		Palette palette;
		for (u32 i = 1; i < voxel::k_palette_size; ++i) {
			palette.entries[i].albedo_r = 160;
			palette.entries[i].albedo_g = 160;
			palette.entries[i].albedo_b = 160;
		}
		if (model.paletteUid() != 0 && assets::isReady()) {
			const assets::Handle<voxel::VoxelPalette> loaded = assets::load<voxel::VoxelPalette>(toast::UID(model.paletteUid()));
			if (loaded.hasValue()) {
				palette = loaded->palette();
			}
		}

		std::fill_n(dst, static_cast<usize>(thumb_size) * thumb_size * 4, u8 {0});

		const std::optional<glm::vec3> center_of_mass = voxThumbCenterOfMass(grid);
		if (!center_of_mass.has_value()) {
			return true;
		}
		const VoxThumbCamera cam = voxThumbBuildCamera(grid, *center_of_mass);

		const u32 k_supersample = static_cast<u32>(voxel::voxelParams().thumbnail_supersample);
		const u32 super_size = thumb_size * k_supersample;
		std::vector<RgbaF> samples(static_cast<usize>(super_size) * super_size);

		for (u32 sy = 0; sy < super_size; ++sy) {
			const f32 v = ((((static_cast<f32>(sy) + 0.5f) / static_cast<f32>(super_size)) * -2.0f) + 1.0f) * cam.half_extent;
			for (u32 sx = 0; sx < super_size; ++sx) {
				const f32 u = ((((static_cast<f32>(sx) + 0.5f) / static_cast<f32>(super_size)) * 2.0f) - 1.0f) * cam.half_extent;

				const glm::vec3 plane_point = cam.origin_center + (cam.right * u) + (cam.up * v);
				const glm::vec3 origin = plane_point - (cam.forward * 10000.0f);

				const VoxThumbHit hit = voxThumbRaycast(grid, origin, cam.forward);
				RgbaF& out = samples[(static_cast<usize>(sy) * super_size) + sx];
				if (hit.material != k_empty_palette_index) {
					const glm::vec3 shaded = voxThumbShade(voxThumbAlbedo(palette, hit.material), hit.normal);
					out = {shaded.r, shaded.g, shaded.b, 1.0f};
				}
			}
		}

		for (u32 y = 0; y < thumb_size; ++y) {
			for (u32 x = 0; x < thumb_size; ++x) {
				f32 r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
				for (u32 oy = 0; oy < k_supersample; ++oy) {
					for (u32 ox = 0; ox < k_supersample; ++ox) {
						const RgbaF& s = samples[(static_cast<usize>((y * k_supersample) + oy) * super_size) + (x * k_supersample) + ox];
						r += s.r * s.a;
						g += s.g * s.a;
						b += s.b * s.a;
						a += s.a;
					}
				}
				const f32 k_samples_per_texel = static_cast<f32>(k_supersample * k_supersample);
				a /= k_samples_per_texel;
				if (a > 1e-6f) {
					const f32 inv_coverage_sum = 1.0f / (a * k_samples_per_texel);
					r *= inv_coverage_sum;
					g *= inv_coverage_sum;
					b *= inv_coverage_sum;
				}

				u8* px = &dst[((static_cast<usize>(y) * thumb_size) + x) * 4];
				px[0] = static_cast<u8>(std::clamp(r * 255.0f, 0.0f, 255.0f));
				px[1] = static_cast<u8>(std::clamp(g * 255.0f, 0.0f, 255.0f));
				px[2] = static_cast<u8>(std::clamp(b * 255.0f, 0.0f, 255.0f));
				px[3] = static_cast<u8>(std::clamp(a * 255.0f, 0.0f, 255.0f));
			}
		}

		return true;
	} catch (const std::exception& e) {
		TOAST_ERROR("Voxel", "thumbnail failed: {}", e.what());
		return false;
	}
}

}
