#include "debug/voxel_debug.hpp"
#include "passes/debug/selection_outline.hpp"
#include "passes/geometry/voxel_pass.hpp"
#include "passes/lighting/shadow_pass.hpp"
#include "passes/lighting/traced_specular_pass.hpp"
#include "renderer/scene.hpp"
#include "renderer/viewport.hpp"
#include "settings/renderer_settings.hpp"
#include "voxel/render/node_registry.hpp"
#include "voxel/render_hooks.hpp"
#include "vulkan_renderer.hpp"

#include <glm/gtc/matrix_inverse.hpp>
#include <ranges>
#include <toast/profiler_phases.hpp>
#include <toast/services.hpp>
#include <voxel/nodes/voxel_node.hpp>
#include <voxel/runtime_pool.hpp>
#include <voxel/volume_bounds.hpp>
#include <voxel/voxel_constants.hpp>

#if defined(_WIN32) && defined(TOAST_DEV_TOOLS)
#include <nsight/NGFX_GPUTrace_Vulkan.h>
#include <nsight/NGFX_GraphicsCapture_Vulkan.h>
#endif

#ifdef MemoryBarrier
#undef MemoryBarrier
#endif

namespace renderer {

namespace {

[[nodiscard]]
auto defaultVoxelPalette() -> const voxel::Palette& {
	return voxel::defaultPalette();
}

[[nodiscard]]
auto voxelFragmentRenderId(uint64_t fragment) -> uint64_t {
	return 0xF7A6'1D00'0000'0000ull ^ fragment;
}

[[nodiscard]]

[[nodiscard]]
auto collisionVolume(const glm::mat4& model, const glm::mat4& inverse, const glm::vec4& sphere, glm::uvec3 dims, uint32_t record)
    -> VoxelCollisionWorld::Volume {
	const glm::vec3 half = voxel::localExtent(dims) * 0.5f;
	const glm::vec3 centre = glm::vec3(model * glm::vec4(half, 1.0f));
	const glm::mat3 linear(model);
	const glm::vec3 reach = (glm::abs(linear[0]) * half.x) + (glm::abs(linear[1]) * half.y) + (glm::abs(linear[2]) * half.z);
	const glm::vec3 box_min = centre - reach;
	const glm::vec3 box_max = centre + reach;
	glm::mat4 world_to_voxel = inverse;
	const float to_voxel_units = 1.0f / voxel::k_voxel_size;
	for (int column = 0; column < 4; ++column) {
		world_to_voxel[column] = glm::vec4(glm::vec3(inverse[column]) * to_voxel_units, inverse[column].w);
	}
	return VoxelCollisionWorld::Volume {
	  .world_to_voxel = world_to_voxel,
	  .bounds_center = glm::vec3(sphere),
	  .bounds_radius = sphere.w,
	  .box_min = box_min,
	  .box_max = box_max,
	  .record_index = record,
	};
}

auto brickCoord(const voxel::gpu::VolumeRecord& record, uint32_t index) -> uint32_t {
	const uint32_t x = index % record.brick_dims_x;
	const uint32_t y = (index / record.brick_dims_x) % record.brick_dims_y;
	const uint32_t z = index / (record.brick_dims_x * record.brick_dims_y);
	return x | (y << k_brick_coord_bits) | (z << (2 * k_brick_coord_bits));
}

auto hashBricks(const VoxelBrickList& list) -> uint64_t {
	uint64_t hash = 14695981039346656037ull;
	const auto mix = [&hash](uint32_t word) { hash = (hash ^ word) * 1099511628211ull; };
	for (const uint32_t brick : list.occupied) {
		mix(brick);
	}
	mix(0xFFFFFFFFu);
	for (const uint32_t brick : list.glass) {
		mix(brick);
	}
	mix(list.dims.x);
	mix(list.dims.y);
	mix(list.dims.z);
	return hash;
}

[[nodiscard]]
auto packedBrickLists(
    const voxel::gpu::PackedScene& scene, const VoxelGpuStorage& storage, const VoxelGpuStorage* previous,
    std::span<const VolumeDelta> deltas
) -> std::vector<std::shared_ptr<const VoxelBrickList>> {
	std::unordered_set<uint64_t> dirty;
	for (const VolumeDelta& delta : deltas) {
		if (delta.unknown || !delta.bricks.empty()) {
			dirty.insert(delta.node_rid);
		}
	}

	std::vector<std::shared_ptr<const VoxelBrickList>> out(scene.records.size());
	for (uint32_t r = 0; r < scene.records.size(); ++r) {
		const uint64_t rid = storage.nodeRid(r);
		if (rid == 0) {
			continue;
		}
		const voxel::gpu::VolumeRecord& record = scene.records[r];
		const glm::uvec3 dims(record.brick_dims_x, record.brick_dims_y, record.brick_dims_z);

		// palette change appends a new record for the same rid
		if (previous != nullptr && !dirty.contains(rid) && previous->recordIndexOf(rid) == r) {
			const auto& old = previous->brickList(r);
			if (old != nullptr && old->dims == dims) {
				out[r] = old;
				continue;
			}
		}

		auto list = std::make_shared<VoxelBrickList>();
		list->dims = dims;
		list->glass_indices = voxel::gpu::glassBricks(scene, r);
		list->glass.reserve(list->glass_indices.size());
		for (const uint32_t index : list->glass_indices) {
			list->glass.push_back(brickCoord(record, index));
		}
		const uint32_t count = record.brick_dims_x * record.brick_dims_y * record.brick_dims_z;
		for (uint32_t i = 0; i < count; ++i) {
			if (voxel::BrickEntry {scene.grids[record.grid_offset + i]}.tag() != voxel::BrickTag::empty) {
				list->occupied.push_back(brickCoord(record, i));
			}
		}
		list->hash = hashBricks(*list);
		out[r] = std::move(list);
	}
	return out;
}

}

auto VulkanRenderer::voxelCollisionWorld() const -> std::shared_ptr<const VoxelCollisionWorld> {
	// i need a way of getting this on the physics thread without the engine exploding so just lock it for a sec
	// i don't think this is that bad of an idea but maybe it's like bad idk
	std::scoped_lock lock(m_voxel_collision_mutex);
	return m_voxel_collision_world;
}

void VulkanRenderer::buildVoxelProxies(RenderFrame& frame) {
	ZoneScoped;

	auto& nodes = m_tick_voxel_nodes;
	{
		if (auto* registry = voxel::render::NodeRegistry::get()) {
			nodes = registry->snapshot();
		} else {
			nodes.clear();
		}
	}

	if (m_voxel_storage_pending) {
		if (m_voxel_storage_pending->isReady()) {
			m_voxel_storage = std::move(m_voxel_storage_pending);
			m_voxel_storage_pending.reset();
			m_voxel_change_tracker.published();
		} else if (m_voxel_storage_pending->hasFailed()) {
			if (!m_voxel_upload_failed_warned) {
				m_voxel_upload_failed_warned = true;
				TOAST_ERROR("Render", "Voxel scene upload failed; voxel volumes draw from the previous upload, if any");
			}
			m_voxel_storage_pending.reset();
			m_voxel_patcher.reset();
		}
	}

	// chatty vibed this
	const auto part_render_id = [](uint64_t node_rid, uint64_t part_key) {
		uint64_t mixed = (node_rid * 0x9E3779B97F4A7C15ull) ^ ((part_key + 0x7F4A7C15ull) * 0xC2B2AE3D27D4EB4Full);
		mixed ^= mixed >> 29;
		return (mixed & 0x3FFFFFFFFFFFFFFFull) | (uint64_t {1} << 62);
	};

	auto* render_hooks = toast::services::get<voxel::IRenderHooks>();

	using Gathered = VoxelGathered;
	auto& gathered = m_voxel_gathered;
	auto& key = m_voxel_gathered_key;
	gathered.clear();
	key.clear();

	std::unique_lock voxel_lock {voxel::runtimePoolMutex()};

	for (auto* node : nodes) {
		if (node == nullptr || !node->enabled()) {
			continue;
		}
		static const glm::mat4 k_identity(1.0f);
		const glm::mat4* drawn_transform = ownerTransform(*node);
		const bool hidden = drawn_transform == nullptr;
		const glm::mat4* owner_transform = hidden ? &k_identity : drawn_transform;

		// volumes that doesn't ahve any voxels
		for (const voxel::VoxelOutlineGhost& ghost : node->outlineGhosts()) {
			if (ghost.volume == nullptr) {
				continue;
			}
			const voxel::Palette* ghost_palette = node->resolvedPalette();
			if (ghost_palette == nullptr) {
				ghost_palette = &defaultVoxelPalette();
			}
			const uint64_t id = part_render_id(node->rid(), ghost.piece_rid ^ 0x6F75'746C'696E'6500ull);
			// clang-format off
			gathered.push_back(Gathered {
				.id = id,
				.volume = ghost.volume.get(),
				.palette = ghost_palette,
				.model = *owner_transform * node->getWorldTransform() * ghost.localTransform(),
#if defined(TOAST_DEV_TOOLS)
				.debug_name = node->name(),
				.debug_suffix = " outline",
#endif
				.data_only = true,
				.node = node,
				.outline_only = !hidden
			});
			key.push_back({
				.node_rid = id,
				.revision = ghost.generation,
				.content = ghost.volume->revision(),
				.palette = ghost_palette,
				.palette_revision = ghost_palette->revision
			});
			// clang-format on
		}

		if (node->usesParts()) {
			const voxel::Palette* parts_palette = node->resolvedPalette();
			if (parts_palette == nullptr) {
				parts_palette = &defaultVoxelPalette();
			}
			for (const voxel::VoxelPart& part : node->parts()) {
				if (part.volume == nullptr) {
					continue;
				}
				glm::mat4 model {1.0f};
				if (!hidden) {
					glm::mat4 pose = node->getWorldTransform();
					if (part.has_pose) {
						pose = glm::translate(glm::mat4(1.0f), part.pose_position) * glm::mat4_cast(part.pose_rotation);
					}
					model = *owner_transform * (render_hooks != nullptr ? render_hooks->bodyPoseDelta(part.body) : glm::mat4(1.0f)) * pose *
					        part.localTransform();
				}
				const uint64_t id = part_render_id(node->rid(), part.key);
				// clang-format off
				gathered.push_back(Gathered {
					.id = id,
					.volume = part.volume.get(),
					.palette = parts_palette,
					.model = model,
#if defined(TOAST_DEV_TOOLS)
					.debug_name = node->name(),
#endif
					.data_only = hidden,
					.node = node,
					.outline_id = node->rid(),
					.piece_outlined = std::ranges::any_of(part.outline_rids, [this](uint64_t rid) { return isOutlined(rid); }),
					.highlight = node->highlightColor()
				});
				key.push_back({
					.node_rid = id,
					.revision = part.revision,
					.content = part.volume->revision(),
					.palette = parts_palette,
					.palette_revision = parts_palette->revision
				});
				// clang-format on
			}
			continue;
		}

		voxel::Volume* volume = node->volume();
		if (volume == nullptr) {
			continue;
		}
		const voxel::Palette* palette = node->resolvedPalette();
		if (palette == nullptr) {
			palette = &defaultVoxelPalette();
		}

		// clang-format off
		gathered.push_back(Gathered {
			.id = node->rid(),
			.volume = volume,
			.palette = palette,
			.model = hidden ? glm::mat4(1.0f)
			                : *owner_transform * renderer::poseDelta(*node) * node->getWorldTransform() * node->volumeLocalTransform(),
#if defined(TOAST_DEV_TOOLS)
			.debug_name = node->name(),
#endif
			.data_only = hidden,
			.node = node,
			.highlight = node->highlightColor()
		});
		key.push_back({
			.node_rid = node->rid(),
			.revision = node->revision(),
			.content = volume->revision(),
			.palette = palette,
			.palette_revision = palette->revision
		});
		// clang-format on
	}

	if (render_hooks != nullptr) {
		std::vector<voxel::FragmentVolume> fragments;
		render_hooks->fragments(fragments);
		std::vector<std::pair<voxel::BodyHandle, bool>> origin_owned;
		const auto owned_by_gathered = [&](voxel::BodyHandle origin) {
			if (const auto known = std::ranges::find(origin_owned, origin, &std::pair<voxel::BodyHandle, bool>::first);
			    known != origin_owned.end()) {
				return known->second;
			}
			bool owned = false;
			const voxel::VoxelNode* checked = nullptr;
			for (const Gathered& g : gathered) {
				if (g.node == nullptr || g.data_only || g.node == checked) {
					continue;
				}
				checked = g.node;
				if (g.node->ownsBody(origin)) {
					owned = true;
					break;
				}
			}
			origin_owned.emplace_back(origin, owned);
			return owned;
		};

		for (const voxel::FragmentVolume& fragment : fragments) {
			if (fragment.volume == nullptr) {
				continue;
			}
			if (fragment.origin != 0 && !owned_by_gathered(fragment.origin)) {
				// do not leak voxel shit to other voxel shit
				continue;
			}

			const voxel::Palette* palette = fragment.palette != nullptr ? fragment.palette : &defaultVoxelPalette();
			const uint64_t id = voxelFragmentRenderId(fragment.id);
			gathered.push_back(
			    {.id = id,
					 .volume = fragment.volume,
					 .palette = palette,
					 .model = fragment.model,
					 .debug_name = "Voxel fragment ",
					 .fragment_slot = fragment.slot}
			);
			key.push_back(
			    {.node_rid = id,
					 .revision = fragment.revision,
					 .content = fragment.volume->revision(),
					 .palette = palette,
					 .palette_revision = palette->revision}
			);
		}
	}

#if defined(TOAST_DEV_TOOLS)
	const bool keep_mirror = voxel_debug::isView(m_render_mode);
#else
	constexpr bool keep_mirror = false;
#endif

	if (m_voxel_storage_pending == nullptr && (key != m_voxel_scene_key || keep_mirror != m_voxel_mirror_kept)) {
		ZoneScopedN("Voxel proxies: repack");
		std::vector<TrackedVolume> tracked;
		tracked.reserve(gathered.size());
		for (const Gathered& entry : gathered) {
			tracked.push_back(
			    {.node_rid = entry.id, .volume = entry.volume, .palette = entry.palette, .palette_revision = entry.palette->revision}
			);
		}
		std::vector<VolumeDelta> deltas;
		m_voxel_change_tracker.observe(
		    tracked,
		    [this](uint64_t node_rid) -> std::optional<glm::uvec3> {
			    const auto record = m_voxel_storage ? m_voxel_storage->recordIndexOf(node_rid) : std::nullopt;
			    return record.has_value() ? std::optional {m_voxel_storage->recordBrickDims(*record)} : std::nullopt;
		    },
		    &deltas
		);

		m_voxel_scene_key = key;
		m_voxel_mirror_kept = keep_mirror;
		m_voxel_upload_failed_warned = false;

		if (gathered.empty()) {
			m_voxel_storage.reset();
			m_voxel_storage_pending.reset();
			m_voxel_change_tracker.reset();
			m_voxel_patcher.reset();
		} else {
			std::vector<voxel::gpu::SceneVolume> scene_volumes;
			std::vector<uint64_t> node_rids;
			std::vector<glm::uvec3> brick_dims;
#if defined(TOAST_DEV_TOOLS)
			VoxelStorageDebugInfo debug;
#endif
			scene_volumes.reserve(gathered.size());
			node_rids.reserve(gathered.size());
			brick_dims.reserve(gathered.size());
			for (const Gathered& entry : gathered) {
				scene_volumes.push_back({.volume = entry.volume, .palette = entry.palette});
				node_rids.push_back(entry.id);
				brick_dims.push_back(entry.volume->brickDims());
			}
#if defined(TOAST_DEV_TOOLS)
			if (keep_mirror) {
				debug.node_names.reserve(gathered.size());
				for (const Gathered& entry : gathered) {
					std::string name {entry.debug_name};
					name += entry.debug_suffix;
					if (entry.fragment_slot != ~0u) {
						name += std::to_string(entry.fragment_slot);
					}
					debug.node_names.push_back(std::move(name));
				}
			}

			const auto pack_start = std::chrono::steady_clock::now();
			const auto elapsed_ms = [&pack_start] {
				return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pack_start).count();
			};
#endif

			std::optional<VoxelScenePatcher::Patched> patched;
			if (!keep_mirror && m_voxel_storage != nullptr && m_voxel_storage->isReady()) {
				patched = m_voxel_patcher.tryPatch(voxel::runtimeBrickPool(), scene_volumes, node_rids, deltas);
			}
			std::optional<uint64_t> patch_sequence;
			if (patched.has_value()) {
				patch_sequence = m_voxel_storage->queuePatch(*m_core, patched->patch);
			}

			if (patch_sequence.has_value()) {
#if defined(TOAST_DEV_TOOLS)
				debug.pack_ms = elapsed_ms();
#endif
				voxel_lock.unlock();

#if defined(TOAST_DEV_TOOLS)
				const voxel::gpu::ScenePatch& patch = patched->patch;
				const VoxelStorageDebugInfo& previous = m_voxel_storage->debugInfo();
				debug.sequence = ++m_voxel_upload_sequence;
				debug.packed_slots = patch.pool_slots;
				debug.packed_palettes = patch.palette_words / voxel::gpu::k_palette_words;

				debug.bricks = previous.bricks;
				debug.bricks.resize(patched->record_rids.size());
				for (size_t i = 0; i < debug.bricks.size() && i < patch.tags.size(); ++i) {
					const auto apply = [](uint32_t count, int32_t delta) {
						return static_cast<uint32_t>(static_cast<int64_t>(count) + delta);
					};
					debug.bricks[i].uniform = apply(debug.bricks[i].uniform, patch.tags[i].uniform);
					debug.bricks[i].shared = apply(debug.bricks[i].shared, patch.tags[i].shared);
					debug.bricks[i].owned = apply(debug.bricks[i].owned, patch.tags[i].owned);
				}
				debug.patched = true;
				debug.patched_bricks = static_cast<uint32_t>(
				    std::accumulate(deltas.begin(), deltas.end(), size_t {0}, [](size_t sum, const VolumeDelta& delta) {
					    return sum + delta.bricks.size();
				    })
				);
#endif

				auto storage = std::make_shared<VoxelGpuStorage>(
				    std::move(patched->record_rids), std::move(patched->record_dims), *m_voxel_storage, *patch_sequence
				);
				storage->setBrickLists(packedBrickLists(m_voxel_patcher.scene(), *storage, m_voxel_storage.get(), deltas));
#if defined(TOAST_DEV_TOOLS)
				storage->setDebugInfo(std::move(debug));
#endif
				storage->setChangeHistory(m_voxel_change_tracker.packed(storage->generation()));
				m_voxel_storage = std::move(storage);
				m_voxel_change_tracker.published();
			} else {
				if (m_voxel_storage != nullptr) {
					const char* reason;
					if (keep_mirror) {
						reason = "a voxel debug view keeps a CPU mirror";
					} else if (not m_voxel_storage->isReady()) {
						reason = "the previous upload is not ready";
					} else if (not patched.has_value()) {
						reason = "dead records or the edit outweigh half the scene";
					} else {
						reason = "the GPU buffers ran out of spare room";
					}

					TOAST_INFO("Render", "Voxel scene uploads every brick again: {}", reason);
				}
				const voxel::BrickPool& brick_pool = voxel::runtimeBrickPool();
				auto packed = std::make_shared<VoxelPackedScene>(VoxelPackedScene {.scene = voxel::gpu::packScene(scene_volumes)});
				// under the voxel lock so staged bricks match the packed scene
				VoxelSceneStaging staging = stageVoxelScene(*m_core, brick_pool, packed->scene);
				const uint32_t packed_slots = staging.slots;
				if (keep_mirror) {
					packed->pool = voxel::gpu::packPool(brick_pool);
				}
#if defined(TOAST_DEV_TOOLS)
				debug.pack_ms = elapsed_ms();
#endif
				voxel_lock.unlock();

#if defined(TOAST_DEV_TOOLS)
				debug.sequence = ++m_voxel_upload_sequence;
				debug.packed_slots = packed_slots;
				debug.packed_palettes = static_cast<uint32_t>(packed->scene.palettes.size() / voxel::gpu::k_palette_words);
				debug.bricks.reserve(packed->scene.records.size());
				for (const voxel::gpu::VolumeRecord& record : packed->scene.records) {
					VoxelStorageDebugInfo::BrickCensus census;
					const uint32_t count = record.brick_dims_x * record.brick_dims_y * record.brick_dims_z;
					for (uint32_t i = 0; i < count; ++i) {
						switch (voxel::BrickEntry {packed->scene.grids[record.grid_offset + i]}.tag()) {
							case voxel::BrickTag::uniform: ++census.uniform; break;
							case voxel::BrickTag::shared: ++census.shared; break;
							case voxel::BrickTag::owned: ++census.owned; break;
							case voxel::BrickTag::empty: break;
						}
					}
					debug.bricks.push_back(census);
				}
				if (keep_mirror) {
					debug.mirror = packed;
				}
#endif

				m_voxel_patcher.adopt(packed->scene, packed_slots, node_rids);

				auto storage = std::make_shared<VoxelGpuStorage>(std::move(node_rids), std::move(brick_dims));
				storage->setBrickLists(packedBrickLists(packed->scene, *storage, nullptr, {}));
#if defined(TOAST_DEV_TOOLS)
				storage->setDebugInfo(std::move(debug));
#endif
				storage->setChangeHistory(m_voxel_change_tracker.packed(storage->generation()));
				queueResourceUpload(std::make_unique<VoxelSceneUpload>(storage, std::move(staging)));
				m_voxel_storage_pending = std::move(storage);
			}
		}
	}

	if (voxel_lock.owns_lock()) {
		voxel_lock.unlock();
	}

	frame.voxel_storage = m_voxel_storage;
	if (!m_voxel_storage) {
		m_voxel_proxy_math.clear();
		m_voxel_collision_storage = nullptr;
		m_voxel_collision_count = 0;
		std::scoped_lock lock(m_voxel_collision_mutex);
		m_voxel_collision_world.reset();
		return;
	}

	const uint64_t proxy_frame = ++m_voxel_proxy_frame;
	const uint64_t storage_generation = m_voxel_storage->generation();
	bool collision_changed = m_voxel_collision_storage != m_voxel_storage.get();

	struct Emit {
		const Gathered* entry;
		VoxelProxyMath* math;
		bool changed;
	};

	std::vector<Emit> work;
	work.reserve(gathered.size());
	bool duplicate = false;

	for (const Gathered& entry : gathered) {
		const uint64_t node_rid = entry.id;
		if (entry.outline_only) {
			if (const std::optional<uint32_t> record = m_voxel_storage->recordIndexOf(node_rid)) {
				const glm::uvec3 dims = m_voxel_storage->recordBrickDims(*record);
				const glm::vec4 sphere = voxel::worldBoundingSphere(entry.model, dims);
				frame.voxel_outline_only.push_back(
				    VoxelVolumeProxy {
				      .model = entry.model,
				      .inverse_model = glm::inverse(entry.model),
				      .previous_model = entry.model,
				      .node_rid = node_rid,
				      .brick_dims = dims,
				      .record_index = *record,
				      .bounds_center = glm::vec3(sphere),
				      .bounds_radius = sphere.w,
				      .mirrored = glm::determinant(entry.model) < 0.0f,
				      .outlined = true,
				    }
				);
			}
			continue;
		}
		if (entry.data_only) {
			continue;
		}
		auto [math_it, inserted] = m_voxel_proxy_math.try_emplace(node_rid);
		VoxelProxyMath& math = math_it->second;
		bool geometry_changed = inserted;
		if (inserted || math.storage_generation != storage_generation) {
			const std::optional<uint32_t> record = m_voxel_storage->recordIndexOf(node_rid);
			if (!record.has_value()) {
				if (inserted) {
					m_voxel_proxy_math.erase(math_it);
				} else {
					math.storage_generation = 0;
				}
				continue;
			}
			const glm::uvec3 dims = m_voxel_storage->recordBrickDims(*record);
			geometry_changed = geometry_changed || math.dims != dims || math.record != *record;
			math.dims = dims;
			math.record = *record;
			math.storage_generation = storage_generation;
		}
		const glm::mat4& model = entry.model;
		// duplicate ids share math so only a single chunk can handle them
		duplicate = duplicate || (!inserted && math.frame == proxy_frame);
		const bool changed = geometry_changed || math.model != model;
		if (changed) {
			math.model = model;
			collision_changed = true;
		}
		math.frame = proxy_frame;

		if (inserted) {
			math.has_previous = false;
		} else if (math.drawn_epoch < m_voxel_motion_epoch) {
			math.has_previous = math.drawn_epoch + 1 == m_voxel_motion_epoch;
			math.previous_model = math.drawn_model;
		}
		math.drawn_model = model;
		math.drawn_epoch = m_voxel_motion_epoch;
		work.push_back({.entry = &entry, .math = &math, .changed = changed});
	}

	// each item owns its math and output slots so chunks never share writes
	const size_t base = frame.voxel_instances.size();
	frame.voxel_instances.resize(base + work.size());
	m_voxel_collision_volumes.resize(work.size());
	const auto emit = [&](size_t begin, size_t end) {
		for (size_t i = begin; i < end; ++i) {
			const Emit& item = work[i];
			const Gathered& entry = *item.entry;
			VoxelProxyMath& math = *item.math;
			const glm::mat4& model = entry.model;
			if (item.changed) {
				// voxel models are affine so affineInverse is enough
				math.inverse = glm::affineInverse(model);
				math.sphere = voxel::worldBoundingSphere(model, math.dims);
				math.mirrored = glm::determinant(glm::mat3(model)) < 0.0f;
				math.collision = collisionVolume(model, math.inverse, math.sphere, math.dims, math.record);
			}
			m_voxel_collision_volumes[i] = math.collision;
			frame.voxel_instances[base + i] = VoxelVolumeProxy {
			  .model = model,
			  .inverse_model = math.inverse,
			  .previous_model = math.has_previous ? math.previous_model : model,
			  .highlight = entry.highlight,
			  .node_rid = entry.id,
			  .brick_dims = math.dims,
			  .record_index = math.record,
			  .bounds_center = glm::vec3(math.sphere),
			  .bounds_radius = math.sphere.w,
			  .has_previous = math.has_previous,
			  .mirrored = math.mirrored,
			  .outlined = entry.piece_outlined || isOutlined(entry.outline_id != 0 ? entry.outline_id : entry.id),
			};
		}
	};
	{
		ZoneScopedN("Voxel proxies: emit");
		constexpr size_t k_emit_chunk = 512;
		std::array<PrepareJob, 7> jobs;
		const size_t count = work.size();
		const size_t chunks = duplicate ? 1 : std::clamp<size_t>(count / k_emit_chunk, 1, jobs.size() + 1);
		for (size_t chunk = 1; chunk < chunks; ++chunk) {
			jobs[chunk - 1].start([&emit, chunk, chunks, count] { emit(chunk * count / chunks, (chunk + 1) * count / chunks); });
		}
		emit(0, count / chunks);
		for (PrepareJob& job : jobs) {
			job.join();
		}
	}

	const size_t drawn = frame.voxel_instances.size();
	if (m_voxel_proxy_math.size() > drawn) {
		std::erase_if(m_voxel_proxy_math, [&](const auto& item) { return item.second.frame != proxy_frame; });
	}

	collision_changed = collision_changed || m_voxel_collision_count != drawn;
	if (!collision_changed) {
		return;
	}
	m_voxel_collision_storage = m_voxel_storage.get();
	m_voxel_collision_count = drawn;

	auto collision = std::make_shared<VoxelCollisionWorld>();
	collision->storage = m_voxel_storage;
	collision->volumes = std::move(m_voxel_collision_volumes);
	m_voxel_collision_volumes.reserve(drawn);
	std::scoped_lock lock(m_voxel_collision_mutex);
	m_voxel_collision_world = std::move(collision);
}

}
