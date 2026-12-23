/**
 * @file brick_pool.hpp
 * @author dario
 * @date 08/09/2026
 */

#pragma once

#include "brick.hpp"
#include "voxel_constants.hpp"

#include <atomic>
#include <bit>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <vector>

namespace voxel {

inline constexpr usize k_brick_material_bytes = static_cast<usize>(k_brick_voxel_count);

inline constexpr u32 k_invalid_brick = k_brick_payload_mask;

class VOXEL_API BrickPool {
public:
	explicit BrickPool(u32 capacity);

	[[nodiscard]]
	auto allocate(bool cleared = true) -> u32;

	void free(u32 id);
	void retain(u32 id);
	[[nodiscard]]
	auto referenceCount(u32 id) const noexcept -> u32;

	[[nodiscard]]
	auto material(u32 id) -> std::span<u8, k_brick_material_bytes> {
		assert(isValid(id));
		return std::span<u8, k_brick_material_bytes>(
		    m_material.get() + (static_cast<usize>(id) * k_brick_material_bytes), k_brick_material_bytes
		);
	}

	[[nodiscard]]
	auto material(u32 id) const -> std::span<const u8, k_brick_material_bytes> {
		assert(isValid(id));
		return std::span<const u8, k_brick_material_bytes>(
		    m_material.get() + (static_cast<usize>(id) * k_brick_material_bytes), k_brick_material_bytes
		);
	}

	[[nodiscard]]
	auto occupancy(u32 id) -> BrickOccupancy& {
		assert(isValid(id));
		return m_occupancy[id];
	}

	[[nodiscard]]
	auto occupancy(u32 id) const -> const BrickOccupancy& {
		assert(isValid(id));
		return m_occupancy[id];
	}

	[[nodiscard]]
	auto capacity() const noexcept -> u32 {
		return m_capacity;
	}

	[[nodiscard]]
	auto allocatedCount() const noexcept -> u32 {
		return m_allocated.load(std::memory_order_relaxed);
	}

	[[nodiscard]]
	auto freeCount() const noexcept -> u32 {
		return m_capacity - allocatedCount();
	}

	[[nodiscard]]
	auto slotsInUse() const noexcept -> u32 {
		return m_next_unused.load(std::memory_order_acquire);
	}

	[[nodiscard]]
	auto isValid(u32 id) const noexcept -> bool {
		return id < m_next_unused.load(std::memory_order_acquire);
	}

private:
	void clearBrick(u32 id);

	u32 m_capacity = 0;

	std::atomic<u32> m_next_unused {0};

	std::atomic<u32> m_allocated {0};

	std::atomic<uint64_t> m_free_head;

	struct FreeDeleter {
		void operator()(void* p) const noexcept {
			std::free(p);    // NOLINT(cppcoreguidelines-no-malloc)
		}
	};

	// plain words via std::atomic_ref so arrays are not zeroed by std::atomic
	std::unique_ptr<uint32_t[]> m_next_free;           // NOLINT(modernize-avoid-c-arrays)
	std::unique_ptr<std::atomic<bool>[]> m_is_free;    // NOLINT(modernize-avoid-c-arrays)
	std::unique_ptr<uint32_t[]> m_references;          // NOLINT(modernize-avoid-c-arrays)
	std::unique_ptr<uint8_t[]> m_material;             // NOLINT(modernize-avoid-c-arrays)
	// malloc so no constructor writes it; a slot is cleared or overwritten when allocate hands it out
	std::unique_ptr<BrickOccupancy[], FreeDeleter> m_occupancy;    // NOLINT(modernize-avoid-c-arrays)
};

static_assert(std::atomic_ref<uint32_t>::required_alignment <= alignof(uint32_t), "pool words must be atomic_ref aligned");

static_assert(std::endian::native == std::endian::little, "the brick material layer assumes a little-endian host");

}
