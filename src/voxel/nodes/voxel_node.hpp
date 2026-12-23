/**
 * @file voxel_node.hpp
 * @author dario and Xein
 * @date 11 Sep 2026
 */

#pragma once

#include "voxel.hpp"

#include <algorithm>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <optional>
#include <toast/assets/assets.hpp>
#include <toast/types.hpp>
#include <vector>
#include <voxel/body_hooks.hpp>
#include <voxel/stamp.hpp>
#include <voxel/voxel_constants.hpp>
#include <voxel/voxel_edit.hpp>

namespace voxel {
class VoxelModel;
class VoxelPalette;
}

namespace voxel {

namespace _detail {

[[nodiscard]]
inline auto toVoxel(glm::vec3 pos) noexcept -> glm::ivec3 {
	return {glm::floor(pos)};
}

[[nodiscard]]
inline auto toId(int id) noexcept -> u8 {
	return static_cast<u8>(std::clamp(id, 0, 255));
}

}

enum class SimulationType : u8 {
	static_body = 0,
	kinematic = 1,
	dynamic = 2,
};

enum class BreakAnchor : u8 {
	bottom_face = 0,
	largest_piece = 1,
};

struct VoxelPart {
	u64 key = 0;
	std::unique_ptr<voxel::Volume> volume;
	std::vector<std::unique_ptr<voxel::Volume>> retired;
	glm::ivec3 origin {0};
	u32 revision = 0;
	bool split_pending = false;
	BodyHandle body = 0;
	ShapeHandle shape = 0;
	std::vector<u64> outline_rids;

	bool has_pose = false;
	glm::vec3 pose_position {0.0f};
	glm::quat pose_rotation {1.0f, 0.0f, 0.0f, 0.0f};
	f32 mass = 0.0f;

	[[nodiscard]]
	auto localTransform() const -> glm::mat4 {
		return glm::translate(glm::mat4(1.0f), glm::vec3(origin) * voxel::k_voxel_size);
	}
};

struct VoxelOutlineGhost {
	u64 piece_rid = 0;
	std::unique_ptr<voxel::Volume> volume;
	glm::ivec3 origin {0};
	const void* source = nullptr;
	glm::ivec3 source_offset {0};
	u32 generation = 0;

	[[nodiscard]]
	auto localTransform() const -> glm::mat4 {
		return glm::translate(glm::mat4(1.0f), glm::vec3(origin) * voxel::k_voxel_size);
	}
};

class [[ToastNode, Icon("BoxMesh")]] VOXEL_API VoxelNode : public Voxel {
	friend struct PhysicsAccess;

public:
	static void refreshQueuedVolumes();
	static void deliverQueuedEvents();

	VoxelNode() = default;

	VoxelNode(assets::Handle<voxel::VoxelModel> model) : m_model(std::move(model)) { }

	~VoxelNode() override;

	[[nodiscard, Reflect]]
	auto getModel() const -> const assets::Handle<voxel::VoxelModel>&;

	[[nodiscard]]
	auto getModel() -> assets::Handle<voxel::VoxelModel>&;

	[[Reflect]]
	void setModel(assets::Handle<voxel::VoxelModel> model);

	[[nodiscard, Reflect]]
	auto getPalette() const -> const assets::Handle<voxel::VoxelPalette>&;

	[[Reflect]]
	void setPalette(assets::Handle<voxel::VoxelPalette> palette);

	[[nodiscard, Reflect]]
	auto paletteUid() const -> u64;

	[[nodiscard]]
	auto resolvedModel() const -> const voxel::VoxelModel*;

	[[nodiscard]]
	auto resolvedPalette() -> const voxel::Palette*;

	[[nodiscard]]
	auto resolvedMaterialLibrary() -> const voxel::MaterialLibrary*;

	// [[Reflect]]
	// void editShape() { }

	[[Reflect]]
	auto getVoxel(glm::vec3 pos) -> int;

	[[Reflect]]
	auto getSize() -> glm::vec3;

	[[Reflect]]
	auto getBounds() -> std::vector<glm::vec3>;

	[[Reflect]]
	auto getVoxelCount() -> int;

	[[Reflect]]
	auto worldToVoxel(glm::vec3 pos) -> glm::vec3;

	[[Reflect]]
	auto voxelToWorld(glm::vec3 pos) -> glm::vec3;

	// - replace: Just replaces every voxel
	// - empty_only: Doesn't touch voxels with a Palette ID different than 0
	// - solid_only: Doesn't touch empty voxels
	// - match: Passing an extra palette ID (match_id), it replaces every voxel of that ID

	[[Reflect]]
	void setVoxel(glm::vec3 pos, int id);

	[[Reflect]]
	void removeVoxel(glm::vec3 pos);

	[[Reflect]]
	void fillBox(glm::vec3 min, glm::vec3 max, int id, voxel::WriteMode mode = voxel::WriteMode::replace, int match_id = 0);

	[[Reflect]]
	void fillSphere(glm::vec3 center, f32 radius, int id, voxel::WriteMode mode = voxel::WriteMode::replace, int match_id = 0);

	[[Reflect]]
	void fillCylinder(
	    glm::vec3 a, glm::vec3 b, f32 radius, int id, voxel::WriteMode mode = voxel::WriteMode::replace, int match_id = 0
	);

	[[Reflect]]
	void
	    fillLine(glm::vec3 a, glm::vec3 b, f32 radius, int id, voxel::WriteMode mode = voxel::WriteMode::replace, int match_id = 0);

	[[Reflect]]
	void carveBox(glm::vec3 min, glm::vec3 max);

	[[Reflect]]
	void carveSphere(glm::vec3 center, f32 radius);

	[[Reflect]]
	void setLayers(int included_layers, int excluded_layers);

	[[Reflect]]
	void includeLayer(int layer, bool value = true);

	[[Reflect]]
	void excludeLayer(int layer, bool value = true);

	[[Reflect]]
	void carveCylinder(glm::vec3 a, glm::vec3 b, f32 radius);

	[[Reflect]]
	void carveLine(glm::vec3 a, glm::vec3 b, f32 radius);

	[[Reflect]]
	void paintBox(glm::vec3 min, glm::vec3 max, int id);

	[[Reflect]]
	void paintSphere(glm::vec3 center, f32 radius, int id);

	[[Reflect]]
	void replaceId(int from, int to);

	[[Reflect]]
	void slice(glm::vec3 point, glm::vec3 normal, int side);

	[[Reflect]]
	void extrudeFace(glm::vec3 pos, glm::vec3 normal, int distance);

	[[Reflect]]
	void stamp(
	    const assets::Handle<voxel::VoxelModel>& asset, glm::vec3 pos, glm::quat rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
	    voxel::WriteMode mode = voxel::WriteMode::replace, int match_id = 0
	);

	[[Reflect]]
	auto copy(glm::vec3 min, glm::vec3 max) -> int;

	[[Reflect]]
	void paste(int region, glm::vec3 pos, voxel::WriteMode mode = voxel::WriteMode::replace, int match_id = 0);

	[[Reflect]]
	void clearRegions();

	struct Snapshot {
		std::shared_ptr<const voxel::Volume> volume;
		glm::ivec3 origin {0};
	};

	[[nodiscard]]
	auto snapshot() -> Snapshot;

	void restore(const Snapshot& snapshot);

	signals::Signal<> rebuilt_shape;
	signals::Signal<int, glm::vec3> damaged;
	signals::Signal<int> broke_apart;
	signals::Signal<> emptied;

	signals::Signal<toast::Box<toast::Node>> contact_begin;
	signals::Signal<toast::Box<toast::Node>> contact_end;
	signals::Signal<> went_to_sleep;
	signals::Signal<> woke_up;

	signals::Signal<> grabbed;

	[[Reflect]]
	void sleep();

	[[Reflect]]
	void wake();

	[[Reflect, Button("Edit Voxel"), EditorAction("voxel_editor.open")]]
	void editVoxel() { }

	[[nodiscard]]
	auto volume() -> voxel::Volume*;

	[[nodiscard]]
	auto revision() const noexcept -> u32 {
		return m_revision;
	}

	[[nodiscard]]
	auto voxelOrigin() const noexcept -> glm::ivec3 {
		return m_voxel_origin;
	}

	[[nodiscard]]
	auto volumeLocalTransform() const -> glm::mat4;

	[[nodiscard, Reflect]]
	auto localBoundingSphere() const -> glm::vec4;

	[[nodiscard]]
	auto latticePlacement() const -> std::optional<voxel::LatticePlacement>;

	[[nodiscard]]
	auto renderOnly() const noexcept -> bool {
		return render_only;
	}

	[[nodiscard]]
	virtual auto usesParts() const noexcept -> bool {
		return false;
	}

	[[nodiscard]]
	auto parts() const noexcept -> const std::vector<VoxelPart>& {
		return m_parts;
	}

	[[nodiscard]]
	auto partsRevision() const noexcept -> u32 {
		return m_parts_revision;
	}

	[[nodiscard]]
	auto outlineGhosts() const noexcept -> const std::vector<VoxelOutlineGhost>& {
		return m_outline_ghosts;
	}

	[[nodiscard]]
	auto ownsBody(BodyHandle body) const noexcept -> bool;

	[[nodiscard]]
	auto isSolidAtVoxel(glm::ivec3 voxel) -> bool;

	[[nodiscard]]
	auto solidBounds() -> std::optional<voxel::EditBounds>;

	[[nodiscard]]
	auto raycastVoxels(glm::vec3 origin, glm::vec3 direction, f32 max_t) -> std::optional<voxel::VolumeHit>;

	[[nodiscard]]
	auto getSimulationType() const -> SimulationType {
		return simulation_type;
	}

	void addForce(glm::vec3 force, glm::vec3 offset = {0.0, 0.0, 0.0});

	[[nodiscard]]
	auto highlightColor() const noexcept -> glm::vec4 {
		return highlighted ? highlight_color : glm::vec4(0.0f);
	}

protected:
	virtual void buildShape() { }

	[[nodiscard]]
	virtual auto shapeKey() -> u64 {
		return 0;
	}

	void requestRebuild() noexcept {
		m_rebuild_requested = true;
		queueVolumeRefresh();
	}

	[[nodiscard]]
	virtual auto buildsAsync() -> bool {
		return false;
	}

	virtual void tickAsyncBuild() { }

	void finishShape();

	void init();
	void begin();
	void end();
	void destroy();
	void onEnable();
	void onDisable();
	void editorTick();
	void deliverPendingEvents();
	void queueVolumeRefresh();
	void queueEvents();
	void onReflectedFieldChanged(std::string_view field_name) override;
	void onScriptsReloaded() override;
	void updateInspectorMessages() override;
	void onEditorTransformChanged() override;
	virtual void drawDebug();

	void refreshVolume();
	void releaseVolume();
	void reregisterPhysics();
	void retireVolume();
	void recordDamage(u32 count, glm::vec3 index_sum);
	void recordDamage(u32 count, glm::vec3 index_sum, glm::ivec3 origin);

	auto ensureContains(const voxel::EditBounds& bounds) -> voxel::Volume*;

	auto replaceVolume(const voxel::EditBounds& bounds) -> voxel::Volume*;

	template<typename Kernel>
	void edit(const voxel::EditBounds& local_bounds, bool grows, std::string_view operation, Kernel&& kernel);

	void commitEdit(const voxel::EditResult& result, std::string_view operation);

	[[nodiscard]]
	auto toIndex(glm::ivec3 local) const noexcept -> glm::ivec3 {
		return local - m_voxel_origin;
	}

	[[nodiscard]]
	auto toIndex(glm::vec3 local) const noexcept -> glm::vec3 {
		return local - glm::vec3(m_voxel_origin);
	}

	[[nodiscard]]
	auto toIndex(const voxel::EditBounds& local) const noexcept -> voxel::EditBounds {
		return {local.min - m_voxel_origin, local.max - m_voxel_origin};
	}

	struct ActiveContact {
		BodyHandle other_body = 0;
		toast::Box<toast::Node> other_node;
		u32 shape_pair_count = 0;
	};

	[[nodiscard]]
	auto physicsBound() const noexcept -> bool {
		return m_body != 0;
	}

	template<typename Visit>
	void forEachBody(Visit&& visit) {
		if (m_body != 0) {
			visit(m_body);
		}
		for (const VoxelPart& part : m_parts) {
			if (part.body != 0) {
				visit(part.body);
			}
		}
	}

	template<typename Visit>
	void forEachShape(Visit&& visit) {
		if (m_shape != 0) {
			visit(m_shape);
		}
		for (const VoxelPart& part : m_parts) {
			if (part.shape != 0) {
				visit(part.shape);
			}
		}
	}

	void assignBody(BodyHandle body) noexcept { m_body = body; }

	void assignShape(ShapeHandle shape) noexcept { m_shape = shape; }

	[[nodiscard]]
	auto bodyID() const noexcept -> BodyHandle {
		return m_body;
	}

	[[nodiscard]]
	auto shapeID() const noexcept -> ShapeHandle {
		return m_shape;
	}

	void handleContactBegin(BodyHandle other_body, toast::Box<toast::Node> other_node);
	void handleContactEnd(BodyHandle other_body);

	void applyPhysicsTransform(const glm::vec3& position, const glm::quat& rotation);
	void publishPhysicsState(bool is_awake, const glm::vec3& current_linear_velocity, const glm::vec3& current_angular_velocity);

	[[Reflect]]
	assets::Handle<voxel::VoxelModel> m_model;

	[[Reflect, Name("Palette Override")]]
	assets::Handle<voxel::VoxelPalette> m_palette;

	[[Reflect, Name("Simulation Type"), Enum("Static", "Kinematic", "Dynamic")]]
	SimulationType simulation_type = SimulationType::dynamic;

	[[Reflect, Name("Break Anchor"), Enum("Bottom Face", "Largest Piece")]]
	BreakAnchor break_anchor = BreakAnchor::bottom_face;

	[[Reflect, ReadOnly, Unit("kg")]]
	f32 mass = 0.0f;

	[[Reflect, Group("Physics")]]
	bool render_only = false;

	[[Reflect, Group("Physics"), Layers("excluded"), Name("Layers")]]
	u32 included = 1;

	[[Reflect, Group("Physics"), LayersExcluded]]
	u32 excluded = 0;

	[[Reflect, Group("Physics")]]
	bool allow_sleep = true;

	[[Reflect, Group("Physics"), ReadOnly]]
	bool awake = true;

	[[Reflect, Group("Physics")]]
	f32 gravity_scale = 1.0f;

	[[Reflect, Group("Physics")]]
	bool auto_mass_center = true;

	[[Reflect, Group("Physics"), Unit("m"), ReadOnly("auto_mass_center")]]
	glm::vec3 center_of_mass = {};

	[[Reflect, Group("Physics"), Unit("kg•m²"), ReadOnly("auto_mass_center")]]
	glm::vec3 inertia = {};

	[[Reflect, Group("Physics"), Subgroup("Drag"), Unit("1/s")]]
	f32 linear_damping = 0.0f;
	[[Reflect, Group("Physics"), Subgroup("Drag"), Unit("1/s")]]
	f32 angular_damping = 0.0f;
	[[Reflect, Group("Physics"), Subgroup("Drag")]]
	f32 drag_scale = 1.0f;

	// this will only affect the velocity on kinematic
	[[Reflect, Group("Physics"), Subgroup("Velocities"), Unit("m/s"), ReadOnly]]
	glm::vec3 linear_velocity = {};
	[[Reflect, Group("Physics"), Subgroup("Velocities"), Unit("rad/s"), ReadOnly]]
	glm::vec3 angular_velocity = {};

	[[Reflect, Group("Physics"), Subgroup("Constant Forces"), Unit("N"), ReadOnly]]
	glm::vec3 constant_force = {};
	[[Reflect, Group("Physics"), Subgroup("Constant Forces"), Unit("N•m"), ReadOnly]]
	glm::vec3 constant_torque = {};

	[[Reflect, Name("Lock X"), Group("Physics"), Subgroup("Position Locks"), ReadOnly]]
	bool lock_pos_x = false;
	[[Reflect, Name("Lock Y"), Group("Physics"), Subgroup("Position Locks"), ReadOnly]]
	bool lock_pos_y = false;
	[[Reflect, Name("Lock Z"), Group("Physics"), Subgroup("Position Locks"), ReadOnly]]
	bool lock_pos_z = false;
	[[Reflect, Name("Lock X"), Group("Physics"), Subgroup("Rotation Locks"), ReadOnly]]
	bool lock_rot_x = false;
	[[Reflect, Name("Lock Y"), Group("Physics"), Subgroup("Rotation Locks"), ReadOnly]]
	bool lock_rot_y = false;
	[[Reflect, Name("Lock Z"), Group("Physics"), Subgroup("Rotation Locks"), ReadOnly]]
	bool lock_rot_z = false;

	[[Reflect, Name("Show AABB"), Group("AABB")]]
	bool show_aabb = false;

	[[Reflect, Color, Name("AABB Color"), Group("AABB")]]
	glm::vec4 aabb_color = glm::vec4(1.0f, 0.75f, 0.15f, 0.6f);

	[[Reflect, Name("Fill Shape"), Group("AABB")]]
	bool aabb_fill = false;

	[[Reflect, Group("Highlight")]]
	bool highlighted = false;

	[[Reflect, Color, Group("Highlight")]]
	glm::vec4 highlight_color = glm::vec4(1.0f, 0.2f, 0.2f, 0.6f);

	std::unique_ptr<voxel::Volume> m_volume;
	std::vector<std::unique_ptr<voxel::Volume>> m_retired_volumes;
	std::vector<VoxelPart> m_parts;
	u32 m_parts_revision = 0;
	std::vector<VoxelOutlineGhost> m_outline_ghosts;
	bool m_warned_part_edit = false;
	glm::ivec3 m_voxel_origin {0};
	u32 m_revision = 0;
	const voxel::VoxelModel* m_instanced_from = nullptr;
	assets::Handle<voxel::VoxelPalette> m_model_palette;
	std::vector<std::optional<voxel::Region>> m_regions;

	bool m_volume_stale = false;
	bool m_volume_queued = false;
	bool m_events_queued = false;
	bool m_live = false;
	bool m_rebuild_requested = false;
	bool m_edit_shape_pending = false;
	bool m_split_pending = false;
	bool m_building_shape = false;

	struct PendingEvents {
		u32 damaged_voxels = 0;
		glm::vec3 damaged_sum {0.0f};
		std::vector<int> broken_pieces;
		bool emptied = false;
	};

	PendingEvents m_pending_events;

	BodyHandle m_body = 0;
	ShapeHandle m_shape = 0;
	std::vector<ActiveContact> m_active_contacts;
	bool m_registration_requested = false;

	bool m_registered_proxy = false;
	bool m_debug_visible = false;
	u64 m_shape_key = 0;

	u64 m_reported_wrong_model = 0;
	u64 m_reported_wrong_palette = 0;
};

}
