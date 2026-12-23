/**
 * @file procedural_voxel.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once

#include "voxel_bucket.hpp"
#include "voxel_group.hpp"
#include "voxel_node.hpp"
#include "voxel_piece.hpp"
#include "voxel_volume.hpp"

#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <toast/types.hpp>
#include <unordered_map>
#include <vector>
#include <voxel/stamp.hpp>
#include <voxel/voxel_edit.hpp>

namespace event {
struct ProceduralVoxelLayout;
}

namespace voxel::procedural {
struct Request;
}

namespace voxel {

class [[ToastNode, Color("Magenta")]] VOXEL_API ProceduralVoxel : public VoxelNode {
public:
	struct PieceLayout {
		toast::Box<toast::Node> node;
		PieceKind kind = PieceKind::fill;
		voxel::LatticePlacement placement;
		voxel::EditBounds bounds;
		glm::vec4 average_color {0.0f};
	};

	[[nodiscard]]
	auto layout() const noexcept -> const std::vector<PieceLayout>& {
		return m_layout;
	}

	[[Reflect, Button("Rebuild")]]
	void rebuild();

	[[Reflect, Button("Bake"), EditorAction("voxel_editor.bake")]]
	void bakeVoxel() { }

	void sendLayout();

	[[nodiscard, Reflect]]
	auto getPieceAt(glm::vec3 pos) -> toast::Box<toast::Node>;

	[[nodiscard, Reflect]]
	auto getPieceCount() const noexcept -> int {
		return static_cast<int>(m_layout.size());
	}

	[[nodiscard]]
	auto pickPiece(glm::vec3 origin, glm::vec3 direction) -> VoxelPiece*;

	[[nodiscard]]
	auto pieceAt(glm::ivec3 voxel) -> VoxelPiece*;

	void keepGrids(bool keep) noexcept { m_keep_grids = keep; }

	struct Composed {
		voxel::Volume volume;
		glm::ivec3 origin {0};
	};

	[[nodiscard]]
	static auto partKeyOf(const toast::Node& node) noexcept -> u64 {
		const u64 uid = node.uid().data();
		return uid != 0 ? uid : (u64 {1} << 63) | node.rid();
	}

	struct BakedPart {
		u64 key = 0;
		u64 lead = 0;
		glm::ivec3 origin {0};
		std::unique_ptr<voxel::Volume> volume;
	};

	[[nodiscard]]
	auto bakeParts() -> std::vector<BakedPart>;

	[[nodiscard]]
	auto usesParts() const noexcept -> bool override {
		return true;
	}

	[[nodiscard]]
	auto composePieces(std::span<VoxelPiece* const> only) -> std::optional<Composed>;

	[[nodiscard]]
	auto composeAll() -> std::optional<Composed>;

protected:
	void buildShape() override;
	auto shapeKey() -> u64 override;
	auto buildsAsync() -> bool override;
	void tickAsyncBuild() override;

	void drawDebug() override;

	void end();
	void destroy();

private:
	struct Collected {
		VoxelPiece* piece = nullptr;
		glm::mat4 to_root {1.0f};
		u64 group_key = 0;
	};

	struct Landing {
		VoxelPiece* piece = nullptr;
		VoxelPiece::GridRef grid;
		voxel::LatticePlacement placement;
		voxel::PaletteRemapTable remap {};
		PieceKind kind = PieceKind::fill;
		voxel::WriteMode mode = voxel::WriteMode::replace;
		u8 match_id = 0;
		u64 key = 0;
	};

	struct ComposeInput;
	struct ComposeOutput;

	void collect(toast::Node& node, const glm::mat4& to_root, std::vector<Collected>& out, u64 group_key = 0);

	struct BucketFill {
		VoxelBucket* bucket = nullptr;
		glm::ivec3 seed {0};
	};

	void collectBuckets(toast::Node& node, const glm::mat4& to_root, std::vector<BucketFill>& out);

	[[nodiscard]]
	auto land(const std::vector<Collected>& pieces, bool wait) -> std::vector<Landing>;

	static auto apply(voxel::Volume& target, const Landing& landing, glm::ivec3 origin) -> voxel::EditResult;

	[[nodiscard]]
	auto keyOf(const std::vector<Collected>& pieces) -> u64;

	[[nodiscard]]
	auto layoutOf(const std::vector<Landing>& landings) -> std::vector<PieceLayout>;

	void launchCompose(const std::vector<Collected>& pieces);

	void refreshOutlineGhosts();

	u32 m_ghost_generation = 0;

	void applyComposed(ComposeOutput& output);

	[[nodiscard]]
	auto makeComposeInput(const std::vector<Collected>& pieces, bool wait) -> std::shared_ptr<ComposeInput>;

	static void finishComposeInput(ComposeInput& input);

	[[nodiscard]]
	auto averageColor(const Landing& landing) -> glm::vec3;

	[[nodiscard]]
	auto remapFor(const VoxelPiece& piece) -> voxel::PaletteRemapTable;

	[[nodiscard]]
	auto toolPiece() -> VoxelPiece*;

	std::vector<PieceLayout> m_layout;
	std::vector<PieceLayout> m_pending_layout;
	bool m_keep_grids = false;

	std::future<std::shared_ptr<ComposeOutput>> m_compose_job;
	std::shared_ptr<ComposeOutput> m_last_compose;
	bool m_compose_wanted = false;
	bool m_pending_projections = false;

	std::shared_ptr<const procedural::Request> m_composed;
	u32 m_composed_parts_revision = 0;
	bool m_compose_full = false;

	struct CachedRemap {
		voxel::PaletteRemapTable table {};
		u64 target_uid = 0;
		u32 source_revision = 0;
		u32 target_revision = 0;
	};

	std::unordered_map<u64, CachedRemap> m_remaps;
};

[[nodiscard]]
VOXEL_API auto insideProceduralVoxel(toast::Node& node) -> bool;

[[nodiscard]]
VOXEL_API auto owningProceduralVoxel(toast::Node& node) -> ProceduralVoxel*;

[[nodiscard]]
VOXEL_API auto parentToShape(toast::Node& node) -> glm::mat4;

[[nodiscard]]
VOXEL_API auto piecePlacement(VoxelPiece& piece) -> voxel::LatticePlacement;

[[nodiscard]]
VOXEL_API auto pieceBounds(VoxelPiece& piece) -> voxel::EditBounds;

VOXEL_API void placePiece(VoxelPiece& piece, const voxel::LatticeOrientation& orientation, glm::ivec3 min, glm::ivec3 max);

struct BakeTarget {
	std::function<toast::Box<toast::Node>(toast::Box<toast::Node> into, std::string_view name)> add_group;
	std::function<void(toast::Box<toast::Node> into, const glm::mat4& into_to_shape, std::string_view name, uint64_t key)>
	    add_model;
	std::function<toast::Box<toast::Node>(toast::Box<toast::Node> node, toast::Box<toast::Node> into)> move;
};

VOXEL_API void mirrorBaked(
    toast::Node& source, const toast::Box<toast::Node>& into, const BakeTarget& target,
    const glm::mat4& source_to_shape = glm::mat4(1.0f), const glm::mat4& into_to_shape = glm::mat4(1.0f), bool merged = false
);

[[nodiscard]]
VOXEL_API auto planeToShape(glm::vec4 plane, const voxel::LatticePlacement& placement) noexcept -> glm::vec4;

[[nodiscard]]
VOXEL_API auto planeToPiece(glm::vec4 plane, const voxel::LatticePlacement& placement) noexcept -> glm::vec4;

}
