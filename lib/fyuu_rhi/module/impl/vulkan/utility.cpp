module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <utility>

#include <iterator>

#include <string>

#include <array>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :resource;
import :core;
import :vulkan_utility;

namespace fyuu_rhi::vulkan {
	[[nodiscard]] std::string FormatExtensions(std::span<char const* const> extensions) {
		std::string names;
		for (auto const* name : extensions) {
			std::format_to(std::back_inserter(names), "{}{}", names.empty() ? "" : ", ", name);
		}
		return names;
	}

	[[nodiscard]] vk::SampleCountFlagBits SampleCount(ResourceFlags const& flags) noexcept {
		using Bits = ResourceFlagBits;
		static constexpr std::array s_samples{
		    std::pair{Bits::Sample2, vk::SampleCountFlagBits::e2},
		    std::pair{Bits::Sample4, vk::SampleCountFlagBits::e4},
		    std::pair{Bits::Sample8, vk::SampleCountFlagBits::e8},
		    std::pair{Bits::Sample16, vk::SampleCountFlagBits::e16},
		    std::pair{Bits::Sample32, vk::SampleCountFlagBits::e32},
		    std::pair{Bits::Sample64, vk::SampleCountFlagBits::e64}
		};

		for (auto const& [flag, samples] : s_samples) {
			if (flags.Contains(flag)) {
				return samples;
			}
		}

		return vk::SampleCountFlagBits::e1;
	}
} // namespace fyuu_rhi::vulkan
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
