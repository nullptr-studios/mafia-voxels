#include "connectivity.hpp"

#include <numeric>

namespace voxel {

auto analyseConnectivity(const Volume& volume, ConnectivityCache* cache) -> Connectivity {
	ZoneScopedN("voxel::AnalyseConnectivity");

	Connectivity out;
	const glm::uvec3 dims = volume.brickDims();
	const u32 brick_count = dims.x * dims.y * dims.z;
	const auto slot_of = [&](glm::ivec3 brick) {
		return static_cast<u32>(brick.x) + (static_cast<u32>(brick.y) * dims.x) + (static_cast<u32>(brick.z) * dims.x * dims.y);
	};

	// pieces of brick s are first_piece[s] .. first_piece[s + 1]
	std::vector<u32> first_piece(brick_count + 1u, 0u);
	std::vector<BrickFaces> faces;
	const bool reuse = cache != nullptr && cache->dims == dims;
	usize cursor = 0;
	u32 filled = 0;
	u32 reused = 0;
	volume.forEachSolidBrick([&](glm::ivec3 brick, u32 slot) {
		std::fill(first_piece.begin() + filled, first_piece.begin() + slot + 1, static_cast<u32>(out.pieces.size()));
		filled = slot + 1;
		const BrickOccupancy& occupancy = *volume.occupancyPointer(brick);

		if (reuse) {
			while (cursor < cache->pieces.size() && slot_of(cache->pieces[cursor].brick) < slot) {
				++cursor;
			}
			usize end = cursor;
			BrickOccupancy merged {};
			while (end < cache->pieces.size() && slot_of(cache->pieces[end].brick) == slot) {
				merged = merged | cache->pieces[end].voxels;
				++end;
			}
			const bool unchanged = end > cursor && merged == occupancy;
			if (unchanged) {
				for (usize i = cursor; i < end; ++i) {
					out.pieces.push_back(BrickPiece {.brick = brick, .voxels = cache->pieces[i].voxels});
					faces.push_back(cache->faces[i]);
				}
				++reused;
			}
			cursor = end;
			if (unchanged) {
				return;
			}
		}
		forEachBrickComponent(occupancy, [&](const BrickOccupancy& part) {
			out.pieces.push_back(BrickPiece {.brick = brick, .voxels = part});
			faces.push_back(computeFaces(part));
		});
	});
	std::fill(first_piece.begin() + filled, first_piece.end(), static_cast<u32>(out.pieces.size()));
	ZoneValue(static_cast<u64>(reused));

	const auto piece_count = static_cast<u32>(out.pieces.size());
	std::vector<u32> parent(piece_count);
	std::iota(parent.begin(), parent.end(), 0u);
	std::vector<u32> set_size(piece_count, 1u);

	const auto find = [&](u32 i) {
		while (parent[i] != i) {
			parent[i] = parent[parent[i]];    // path halving
			i = parent[i];
		}
		return i;
	};
	const auto unite = [&](u32 a, u32 b) {
		a = find(a);
		b = find(b);
		if (a == b) {
			return;
		}
		if (set_size[a] < set_size[b]) {
			std::swap(a, b);
		}
		parent[b] = a;
		set_size[a] += set_size[b];
	};

	volume.forEachSolidBrick([&](glm::ivec3 brick, u32 here) {
		for (i32 axis = 0; axis < 3; ++axis) {
			glm::ivec3 next = brick;
			next[axis] += 1;
			if (std::cmp_greater_equal(next[axis], dims[axis])) {
				continue;
			}
			const u32 there = slot_of(next);

			for (u32 p = first_piece[here]; p < first_piece[here + 1u]; ++p) {
				u64 outward = faces[p].pos_z;
				if (axis == 0) {
					outward = faces[p].pos_x;
				} else if (axis == 1) {
					outward = faces[p].pos_y;
				}
				for (u32 q = first_piece[there]; q < first_piece[there + 1u]; ++q) {
					u64 inward = faces[q].neg_z;
					if (axis == 0) {
						inward = faces[q].neg_x;
					} else if (axis == 1) {
						inward = faces[q].neg_y;
					}
					if (facesConnect(outward, inward)) {
						unite(p, q);
					}
				}
			}
		}
	});

	std::vector<u32> label(piece_count, k_no_component);
	for (u32 i = 0; i < piece_count; ++i) {
		const u32 root = find(i);
		if (label[root] == k_no_component) {
			label[root] = out.component_count++;
		}
		out.pieces[i].component = label[root];
	}

	if (cache != nullptr) {
		cache->dims = dims;
		cache->pieces = out.pieces;
		cache->faces = std::move(faces);
	}
	return out;
}

}
