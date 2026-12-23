/**
 * @file pass_registry.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include "renderer/passes.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <string_view>
#include <toast/module.hpp>
#include <vector>

namespace renderer {

class PassRegistry {
public:
	template<class T>
	struct Entry {
		u64 id = 0;
		toast::ModuleId module;
		i32 order = 0;
		u64 sequence = 0;
		std::shared_ptr<T> pass;
	};

	template<class T>
	using Snapshot = std::shared_ptr<const std::vector<Entry<T>>>;

	PassRegistry();
	~PassRegistry();

	PassRegistry(const PassRegistry&) = delete;
	auto operator=(const PassRegistry&) -> PassRegistry& = delete;

	auto add(std::unique_ptr<IRenderPass> pass, i32 order) -> PassHandle;
	auto add(std::unique_ptr<IPostProcessPass> pass, i32 order) -> PassHandle;
	auto add(std::unique_ptr<IComputePass> pass, i32 order) -> PassHandle;
	void remove(PassHandle handle);

	void setRetireSink(std::function<void(std::shared_ptr<void>)> sink);

	void removeAll();

	void removeModule(toast::ModuleId module);

	[[nodiscard]]
	auto renderPasses() const -> Snapshot<IRenderPass>;
	[[nodiscard]]
	auto postProcessPasses() const -> Snapshot<IPostProcessPass>;
	[[nodiscard]]
	auto computePasses() const -> Snapshot<IComputePass>;

	[[nodiscard]]
	auto list() const -> std::vector<PassInfo>;
	auto setEnabled(std::string_view name, bool enabled) -> bool;

	static void install(PassRegistry* registry) noexcept;
	[[nodiscard]]
	static auto current() noexcept -> PassRegistry*;

private:
	template<class T>
	auto insert(std::vector<Entry<T>>& list, Snapshot<T>& snapshot, std::unique_ptr<T> pass, i32 order) -> PassHandle;
	template<class T>
	static void publish(const std::vector<Entry<T>>& list, Snapshot<T>& snapshot);

	mutable std::mutex m_mutex;
	std::function<void(std::shared_ptr<void>)> m_retire;
	u64 m_next_id = 1;
	u64 m_next_sequence = 0;
	std::vector<Entry<IRenderPass>> m_render;
	std::vector<Entry<IPostProcessPass>> m_post;
	std::vector<Entry<IComputePass>> m_compute;
	Snapshot<IRenderPass> m_render_snapshot;
	Snapshot<IPostProcessPass> m_post_snapshot;
	Snapshot<IComputePass> m_compute_snapshot;
};

}
