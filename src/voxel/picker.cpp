#include "picker.hpp"

#include "volume_bounds.hpp"
#include "voxel_constants.hpp"

#include <algorithm>
#include <limits>
#include <renderer/assets/mesh.hpp>
#include <renderer/nodes/mesh_node.hpp>
#include <toast/reflect/reflect.hpp>
#include <toast/world/picking.hpp>
#include <voxel/nodes/voxel_node.hpp>
#include <voxel/voxel_edit.hpp>

namespace voxel {

namespace {

auto meshRayHit(const renderer::Mesh& mesh, glm::vec3 origin, glm::vec3 direction, f32 max_t) -> std::optional<f32> {
	const auto& vertices = mesh.vertices();
	const auto& indices = mesh.indices();
	std::optional<f32> nearest;
	for (usize i = 0; i + 2 < indices.size(); i += 3) {
		const glm::vec3 a = vertices[indices[i]].position;
		const glm::vec3 ab = glm::vec3(vertices[indices[i + 1]].position) - a;
		const glm::vec3 ac = glm::vec3(vertices[indices[i + 2]].position) - a;
		const glm::vec3 p = glm::cross(direction, ac);
		const f32 det = glm::dot(ab, p);
		if (det == 0.0F) {
			continue;
		}
		const f32 inverse = 1.0F / det;
		const glm::vec3 s = origin - a;
		const glm::vec3 q = glm::cross(s, ab);
		const f32 u = glm::dot(s, p) * inverse;
		const f32 v = glm::dot(direction, q) * inverse;
		const f32 t = glm::dot(ac, q) * inverse;
		// phrased so NaN from a sliver triangle fails
		if (u >= 0.0F && v >= 0.0F && u + v <= 1.0F && t >= 0.0F && t < max_t) {
			max_t = t;
			nearest = t;
		}
	}
	return nearest;
}

auto raySphereEntry(glm::vec3 origin, glm::vec3 direction, glm::vec4 sphere) -> std::optional<f32> {
	const glm::vec3 to_centre = glm::vec3(sphere) - origin;
	const f32 along = glm::dot(to_centre, direction);
	const f32 miss = glm::dot(to_centre, to_centre) - (along * along);
	const f32 radius_squared = sphere.w * sphere.w;
	if (miss > radius_squared) {
		return std::nullopt;
	}
	const f32 half_chord = std::sqrt(radius_squared - miss);
	if (along + half_chord < 0.0F) {
		return std::nullopt;
	}
	return std::max(0.0F, along - half_chord);
}

struct Candidate {
	toast::Box<toast::Node> node;
	const Volume* volume = nullptr;
	renderer::MeshNode* mesh = nullptr;
	glm::mat4 to_local {1.0F};
	f32 entry = 0.0F;
};

auto pickVoxelsAndMeshes(const toast::Box<toast::Node>& root, glm::vec3 origin, glm::vec3 direction)
    -> std::optional<toast::picking::Hit> {
	if (!root.exists()) {
		return std::nullopt;
	}

	std::vector<Candidate> candidates;
	const auto visit = [&](const auto& self, toast::Box<toast::Node> node) -> void {
		if (!node.exists() || !node->enabled()) {
			return;
		}
		if (auto* voxels = reflect_cast<VoxelNode>(&*node)) {
			voxels->syncTransform();
			const auto add = [&](const Volume* volume, const glm::mat4& model) {
				if (const auto entry = raySphereEntry(origin, direction, worldBoundingSphere(model, volume->brickDims()))) {
					candidates.push_back({.node = node, .volume = volume, .to_local = glm::inverse(model), .entry = *entry});
				}
			};
			if (voxels->usesParts()) {
				for (const VoxelPart& part : voxels->parts()) {
					if (part.volume != nullptr) {
						add(part.volume.get(), voxels->getWorldTransform() * part.localTransform());
					}
				}
			} else if (const Volume* volume = voxels->volume()) {
				add(volume, voxels->getWorldTransform() * voxels->volumeLocalTransform());
			}
		} else if (auto* mesh = reflect_cast<renderer::MeshNode>(&*node); mesh != nullptr && mesh->getMesh().hasValue()) {
			mesh->syncTransform();
			const glm::mat4& world = mesh->getWorldTransform();
			const glm::vec4 local = mesh->getMesh()->boundingSphere();
			const f32 radius =
			    local.w *
			    std::max({glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2]))});
			const glm::vec4 sphere(glm::vec3(world * glm::vec4(glm::vec3(local), 1.0F)), radius);
			if (const auto entry = raySphereEntry(origin, direction, sphere)) {
				candidates.push_back({.node = node, .mesh = mesh, .to_local = glm::inverse(world), .entry = *entry});
			}
		}
		for (const toast::Box<toast::Node>& child : node->children()) {
			self(self, child);
		}
	};
	visit(visit, root);

	// near bounds first so the exact tests stop once a hit beats the next bounds
	std::ranges::sort(candidates, {}, &Candidate::entry);
	const auto nearest = [&](bool voxels) -> std::pair<toast::Box<toast::Node>, f32> {
		toast::Box<toast::Node> best;
		f32 best_t = std::numeric_limits<f32>::max();
		for (const Candidate& candidate : candidates) {
			if ((candidate.volume != nullptr) != voxels) {
				continue;
			}
			if (candidate.entry >= best_t) {
				break;
			}
			// along step one unit is a world metre
			const glm::vec3 local_origin = glm::vec3(candidate.to_local * glm::vec4(origin, 1.0F));
			const glm::vec3 step = glm::vec3(candidate.to_local * glm::vec4(direction, 0.0F));
			std::optional<f32> t;
			if (candidate.volume != nullptr) {
				if (const auto hit = raycast(*candidate.volume, local_origin / k_voxel_size, step / k_voxel_size, best_t)) {
					t = hit->t;
				}
			} else {
				t = meshRayHit(candidate.mesh->getMesh().get(), local_origin, step, best_t);
			}
			if (t.has_value() && *t < best_t) {
				best_t = *t;
				best = candidate.node;
			}
		}
		return {best, best_t};
	};

	// voxels outrank meshes so a mesh in front of or under a volume never takes its click
	std::pair<toast::Box<toast::Node>, f32> hit = nearest(true);
	if (!hit.first.exists()) {
		hit = nearest(false);
	}
	if (!hit.first.exists()) {
		return std::nullopt;
	}
	return toast::picking::Hit {.node = std::move(hit.first), .t = hit.second};
}

u64 s_picker = 0;

}

void installPicker() {
	s_picker = toast::picking::add(pickVoxelsAndMeshes);
}

void removePicker() {
	if (s_picker != 0) {
		toast::picking::remove(s_picker);
		s_picker = 0;
	}
}

}
