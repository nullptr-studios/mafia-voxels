/**
 * @file game_pass.hpp
 * @author dario
 * @date 16 Nov 2026
 */

#pragma once

#include <array>
#include <toast/types.hpp>

namespace renderer {

enum class GamePassStage : u8 {
	world,
	overlay,
};

enum class GamePassBlend : u8 {
	opaque,
	alpha,
	additive,
};

class GameView;

struct GameViewDesc {
	const char* name = nullptr;
	u32 width = 256;
	u32 height = 256;
	std::array<f32, 4> clear_color = {0.0F, 0.0F, 0.0F, 0.0F};
	bool depth = false;
};

[[nodiscard]]
VOXEL_API auto createGameView(const GameViewDesc& desc) -> GameView*;

VOXEL_API void destroyGameView(GameView* view);

struct GamePassDesc {
	const char* name = "Game pass";
	const char* shader_uri = nullptr;
	GameView* view = nullptr;
	GamePassStage stage = GamePassStage::world;
	GamePassBlend blend = GamePassBlend::additive;
	bool depth_test = true;
	bool depth_write = false;
	bool reactive = false;
	u32 instance_stride = 0;
	u32 max_instances = 256;
	u32 vertices_per_instance = 6;
};

class GamePass;

[[nodiscard]]
VOXEL_API auto createGamePass(const GamePassDesc& desc) -> GamePass*;

VOXEL_API void setGamePassInstances(GamePass* pass, const void* data, u32 count);

VOXEL_API void destroyGamePass(GamePass* pass);

}
