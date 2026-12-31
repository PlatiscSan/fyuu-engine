module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <cstdint>

#include <variant>

#include <span>
#endif // !defined(__cpp_lib_modules)
module fyuu_rhi:logical_device_dispatching;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :pipeline;
import :pipeline_validation;
import :resource;
import :resource_validation;

namespace fyuu_rhi {
	/** @brief Rejects devices without a native command scheduler. */
	template <class NativeLogicalDevice> struct CreateScheduler {
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] std::monostate operator()() const {
			throw std::logic_error("The selected backend has no command scheduler");
		}
	};

	/** @brief Selects buffer creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateBuffer {
		struct DummyBuffer {};
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummyBuffer operator()(std::size_t, ResourceFlags const&) const {
			return {};
		}
	};

	/** @brief Selects texture creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateTexture {
		struct DummyTexture {};
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummyTexture operator()(
		    std::size_t,
		    std::size_t,
		    std::size_t,
		    std::size_t,
		    ResourceFlags const&,
		    TextureClearValue const&
		) const {
			return {};
		}
	};

	/** @brief Selects sampler creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateSampler {
		struct DummySampler {};
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummySampler operator()(SamplerDescriptor const&) const {
			return {};
		}
	};

	/** @brief Selects BLAS creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateBottomLevelAccelerationStructure {
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummyResource operator()(
		    std::uint32_t
		) const {
			return {};
		}
	};

	/** @brief Selects TLAS creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateTopLevelAccelerationStructure {
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummyResource operator()(
		    std::span<AccelerationStructureInstance const>
		) const {
			return {};
		}
	};

	/** @brief Selects graphics pipeline creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateGraphicsPipeline {
		struct DummyGraphicsPipeline : DummyPipeline {};
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummyGraphicsPipeline operator()(
		    pipeline::GraphicsPipelineDescriptor const&
		) const {
			return {};
		}
	};

	/** @brief Selects compute pipeline creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateComputePipeline {
		struct DummyComputePipeline : DummyPipeline {};
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummyComputePipeline operator()(
		    pipeline::ComputePipelineDescriptor const&
		) const {
			return {};
		}
	};

	/** @brief Selects ray tracing pipeline creation for the native logical device. */
	template <class NativeLogicalDevice> struct CreateRayTracingPipeline {
		struct DummyRayTracingPipeline : DummyPipeline {};
		NativeLogicalDevice const& logical_device;

		[[nodiscard]] DummyRayTracingPipeline operator()(
		    pipeline::RayTracingPipelineDescriptor const&
		) const {
			return {};
		}
	};
} // namespace fyuu_rhi
