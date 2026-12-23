/**
 * @file descriptor_cache.hpp
 * @author dario
 * @date 06/11/2026
 */

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace renderer {

namespace descriptor_cache_detail {
inline std::atomic<uint64_t> target_generation {1};
}

[[nodiscard]]
inline auto targetGeneration() noexcept -> uint64_t {
	return descriptor_cache_detail::target_generation.load(std::memory_order_acquire);
}

inline void bumpTargetGeneration() noexcept {
	descriptor_cache_detail::target_generation.fetch_add(1, std::memory_order_acq_rel);
}

template<typename Key>
class DescriptorCache {
public:
	DescriptorCache() = default;

	explicit DescriptorCache(size_t slots) : m_entries(slots) { }

	void resize(size_t slots) { m_entries.assign(slots, Entry {}); }

	[[nodiscard]]
	auto size() const noexcept -> size_t {
		return m_entries.size();
	}

	[[nodiscard]]
	auto update(size_t slot, const Key& key) -> bool {
		Entry& entry = m_entries[slot];
		const uint64_t generation = targetGeneration();
		if (entry.generation == generation && entry.key == key) {
			return false;
		}
		entry.key = key;
		entry.generation = generation;
		return true;
	}

	[[nodiscard]]
	auto allCurrent() const noexcept -> bool {
		const uint64_t generation = targetGeneration();
		for (const Entry& entry : m_entries) {
			if (entry.generation != generation) {
				return false;
			}
		}
		return true;
	}

	void invalidate() noexcept {
		for (Entry& entry : m_entries) {
			entry.generation = 0;
		}
	}

private:
	struct Entry {
		Key key {};
		uint64_t generation = 0;
	};

	std::vector<Entry> m_entries;
};

}
