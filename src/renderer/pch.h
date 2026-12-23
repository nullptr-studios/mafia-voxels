/**
 * @file pch.h
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include "renderer/core/vulkan_common.hpp"
#include "renderer/core/vulkan_core.hpp"
#include "renderer/core/vulkan_debug.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <toast/events/event.hpp>
#include <toast/events/listener.hpp>
#include <toast/export.hpp>
#include <toast/log.hpp>
#include <toast/thread_pool.hpp>
#include <toast/time.hpp>
#include <toast/types.hpp>
#include <toast/uid.hpp>
#include <tracy/Tracy.hpp>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>
