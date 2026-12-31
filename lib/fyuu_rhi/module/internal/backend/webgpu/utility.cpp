module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <functional>

#include <string>

#include <limits>

#include <cstdint>

#include <array>

#include <string_view>

#include <source_location>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_utility;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :resource;
import :resource_validation;

namespace fyuu_rhi::webgpu {
	/** @brief Dawn can return a non-null error object. Drain all scopes before returning the handle. */
	template <class Describe = std::identity>
	[[nodiscard]] auto CreateWithErrorScopes(
	    auto const& owner,
	    auto const& Create,
	    std::string_view operation,
	    Describe const& DescribeFailure = {},
	    std::source_location const& location = std::source_location::current()
	) {
		return owner.WithDevice([&](wgpu::Device const& device) {
			auto instance = owner.GetInstance();
			static constexpr std::array s_filters{
			    wgpu::ErrorFilter::Internal,
			    wgpu::ErrorFilter::OutOfMemory,
			    wgpu::ErrorFilter::Validation
			};
			for (auto filter : s_filters) {
				device.PushErrorScope(filter);
			}
			auto handle = Create(device);

			struct ScopeResult {
				std::string message;
				wgpu::ErrorType type{wgpu::ErrorType::NoError};
				wgpu::PopErrorScopeStatus status{wgpu::PopErrorScopeStatus::CallbackCancelled};
			};
			ScopeResult failure{.status = wgpu::PopErrorScopeStatus::Success};
			auto wait_status = wgpu::WaitStatus::Success;
			for (std::size_t i = 0; i < s_filters.size(); ++i) {
				ScopeResult result;
				auto const future = device.PopErrorScope(
				    wgpu::CallbackMode::WaitAnyOnly,
				    [](wgpu::PopErrorScopeStatus status,
				       wgpu::ErrorType type,
				       wgpu::StringView message,
				       ScopeResult* result) noexcept {
					    /** @brief Shutdown may cancel a pending callback after a failed wait. */
					    if (status == wgpu::PopErrorScopeStatus::CallbackCancelled) {
						    return;
					    }
					    result->status = status;
					    result->type = type;
					    if (message.data && (status != wgpu::PopErrorScopeStatus::Success ||
					                         type != wgpu::ErrorType::NoError)) {
						    try {
							    result->message.assign(std::string_view(message));
						    } catch (...) {
							    /// @brief Retain the native code if the diagnostic cannot be copied.
						    }
					    }
				    },
				    &result
				);
				auto const status = instance->WaitAny(
				    future, (std::numeric_limits<std::uint64_t>::max)()
				);
				if (status != wgpu::WaitStatus::Success) {
					if (wait_status == wgpu::WaitStatus::Success) {
						wait_status = status;
					}
				} else if (failure.status == wgpu::PopErrorScopeStatus::Success &&
				           failure.type == wgpu::ErrorType::NoError &&
				           (result.status != wgpu::PopErrorScopeStatus::Success ||
				            result.type != wgpu::ErrorType::NoError)) {
					failure = std::move(result);
				}
			}
			if (wait_status != wgpu::WaitStatus::Success) {
				instance.LogAndThrow(
				    wait_status,
				    DescribeFailure(std::format("Instance::WaitAny (PopErrorScope, {})", operation)),
				    location
				);
			}
			if (failure.status != wgpu::PopErrorScopeStatus::Success ||
			    failure.type != wgpu::ErrorType::NoError) {
				auto const description = failure.message.empty() ?
				    std::string(operation) :
				    std::format("{} ({})", operation, failure.message);
				if (failure.status != wgpu::PopErrorScopeStatus::Success) {
					owner.LogAndThrow(
					    failure.status,
					    DescribeFailure(std::format("Device::PopErrorScope ({})", description)),
					    location
					);
				}
				owner.LogAndThrow(failure.type, DescribeFailure(description), location);
			}
			if (!handle) {
				auto const message = DescribeFailure(std::format("{} returned an empty handle", operation));
				owner.WriteLog(log::Level::Error, message, location);
				throw std::runtime_error(message);
			}
			return handle;
		});
	}

	/** @brief Only BC formats require a decoded sampling format and a block size. */
	struct TextureFormat {
		wgpu::TextureFormat native;
		wgpu::TextureFormat decoded{wgpu::TextureFormat::Undefined};
		std::uint32_t block_bytes{};
	};

	[[nodiscard]] TextureFormat WebGPUTextureFormat(
	    fyuu_rhi::ResourceFlags const& flags,
	    auto const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		using Format = wgpu::TextureFormat;
		using Entry = std::pair<Bits, TextureFormat>;
		static constexpr std::array s_formats{
		    Entry{Bits::R8Unorm, {Format::R8Unorm}},
		    Entry{Bits::R8Snorm, {Format::R8Snorm}},
		    Entry{Bits::R8Uint, {Format::R8Uint}},
		    Entry{Bits::R8Sint, {Format::R8Sint}},
		    Entry{Bits::R8G8Unorm, {Format::RG8Unorm}},
		    Entry{Bits::R8G8Snorm, {Format::RG8Snorm}},
		    Entry{Bits::R8G8Uint, {Format::RG8Uint}},
		    Entry{Bits::R8G8Sint, {Format::RG8Sint}},
		    Entry{Bits::R8G8B8A8Unorm, {Format::RGBA8Unorm}},
		    Entry{Bits::R8G8B8A8Snorm, {Format::RGBA8Snorm}},
		    Entry{Bits::R8G8B8A8Uint, {Format::RGBA8Uint}},
		    Entry{Bits::R8G8B8A8Sint, {Format::RGBA8Sint}},
		    Entry{Bits::R8G8B8A8Srgb, {Format::RGBA8UnormSrgb}},
		    Entry{Bits::B8G8R8A8Srgb, {Format::BGRA8UnormSrgb}},
		    Entry{Bits::R16Unorm, {Format::R16Unorm}},
		    Entry{Bits::R16Snorm, {Format::R16Snorm}},
		    Entry{Bits::R16Uint, {Format::R16Uint}},
		    Entry{Bits::R16Sint, {Format::R16Sint}},
		    Entry{Bits::R16Float, {Format::R16Float}},
		    Entry{Bits::R16G16Unorm, {Format::RG16Unorm}},
		    Entry{Bits::R16G16Snorm, {Format::RG16Snorm}},
		    Entry{Bits::R16G16Uint, {Format::RG16Uint}},
		    Entry{Bits::R16G16Sint, {Format::RG16Sint}},
		    Entry{Bits::R16G16Float, {Format::RG16Float}},
		    Entry{Bits::R16G16B16A16Unorm, {Format::RGBA16Unorm}},
		    Entry{Bits::R16G16B16A16Snorm, {Format::RGBA16Snorm}},
		    Entry{Bits::R16G16B16A16Uint, {Format::RGBA16Uint}},
		    Entry{Bits::R16G16B16A16Sint, {Format::RGBA16Sint}},
		    Entry{Bits::R16G16B16A16Float, {Format::RGBA16Float}},
		    Entry{Bits::R32Uint, {Format::R32Uint}},
		    Entry{Bits::R32Sint, {Format::R32Sint}},
		    Entry{Bits::R32Float, {Format::R32Float}},
		    Entry{Bits::R32G32Uint, {Format::RG32Uint}},
		    Entry{Bits::R32G32Sint, {Format::RG32Sint}},
		    Entry{Bits::R32G32Float, {Format::RG32Float}},
		    Entry{Bits::R32G32B32A32Uint, {Format::RGBA32Uint}},
		    Entry{Bits::R32G32B32A32Sint, {Format::RGBA32Sint}},
		    Entry{Bits::R32G32B32A32Float, {Format::RGBA32Float}},
		    Entry{Bits::R10G10B10A2Unorm, {Format::RGB10A2Unorm}},
		    Entry{Bits::R10G10B10A2Uint, {Format::RGB10A2Uint}},
		    Entry{Bits::R11G11B10Float, {Format::RG11B10Ufloat}},
		    Entry{Bits::R9G9B9E5SharedExp, {Format::RGB9E5Ufloat}},
		    Entry{Bits::D16Unorm, {Format::Depth16Unorm}},
		    Entry{Bits::D24UnormS8Uint, {Format::Depth24PlusStencil8}},
		    Entry{Bits::D32Float, {Format::Depth32Float}},
		    Entry{Bits::D32FloatS8X24Uint, {Format::Depth32FloatStencil8}},
		    Entry{Bits::Bc1Unorm, {Format::BC1RGBAUnorm, Format::RGBA8Unorm, 8u}},
		    Entry{Bits::Bc1UnormSrgb, {Format::BC1RGBAUnormSrgb, Format::RGBA8UnormSrgb, 8u}},
		    Entry{Bits::Bc2Unorm, {Format::BC2RGBAUnorm, Format::RGBA8Unorm, 16u}},
		    Entry{Bits::Bc2UnormSrgb, {Format::BC2RGBAUnormSrgb, Format::RGBA8UnormSrgb, 16u}},
		    Entry{Bits::Bc3Unorm, {Format::BC3RGBAUnorm, Format::RGBA8Unorm, 16u}},
		    Entry{Bits::Bc3UnormSrgb, {Format::BC3RGBAUnormSrgb, Format::RGBA8UnormSrgb, 16u}},
		    Entry{Bits::Bc4Unorm, {Format::BC4RUnorm, Format::RGBA16Unorm, 8u}},
		    Entry{Bits::Bc4Snorm, {Format::BC4RSnorm, Format::RGBA16Snorm, 8u}},
		    Entry{Bits::Bc5Unorm, {Format::BC5RGUnorm, Format::RGBA16Unorm, 16u}},
		    Entry{Bits::Bc5Snorm, {Format::BC5RGSnorm, Format::RGBA16Snorm, 16u}},
		    Entry{Bits::Bc6HUfloat, {Format::BC6HRGBUfloat, Format::RGBA16Float, 16u}},
		    Entry{Bits::Bc6HSfloat, {Format::BC6HRGBFloat, Format::RGBA16Float, 16u}},
		    Entry{Bits::Bc7Unorm, {Format::BC7RGBAUnorm, Format::RGBA8Unorm, 16u}},
		    Entry{Bits::Bc7UnormSrgb, {Format::BC7RGBAUnormSrgb, Format::RGBA8UnormSrgb, 16u}}
		};
		return fyuu_rhi::SelectTextureFormat(flags, s_formats, Reject);
	}

	/** @brief Maps both sampler and depth/stencil comparisons by name. */
	template <class Operation>
	[[nodiscard]] wgpu::CompareFunction ComparisonFunction(Operation function) noexcept {
		switch (function) {
			case Operation::Never:
				return wgpu::CompareFunction::Never;
			case Operation::Less:
				return wgpu::CompareFunction::Less;
			case Operation::Equal:
				return wgpu::CompareFunction::Equal;
			case Operation::LessEqual:
				return wgpu::CompareFunction::LessEqual;
			case Operation::Greater:
				return wgpu::CompareFunction::Greater;
			case Operation::NotEqual:
				return wgpu::CompareFunction::NotEqual;
			case Operation::GreaterEqual:
				return wgpu::CompareFunction::GreaterEqual;
			case Operation::Always:
				return wgpu::CompareFunction::Always;
			default:
				return wgpu::CompareFunction::Undefined;
		}
	}
} // namespace fyuu_rhi::webgpu
