module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <cmath>

#include <cstdint>

#include <array>

#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:resource_validation;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;

namespace fyuu_rhi {
	/** @brief Placeholder alternative used when no native view type is available. */
	struct DummyView {};

	/** @brief Placeholder alternative used when no native resource type is available. */
	struct DummyResource {};

	/** @brief Rejects conflicting allocation flags for both buffers and textures. */
	void ValidateAllocationFlags(ResourceFlags const& flags, auto const& Reject) {
		using Bits = ResourceFlagBits;
		if (flags.HasMultipleInRange(Bits::DeviceLocal, Bits::DeviceReadback)) {
			Reject("Conflicting memory access policies");
		}
		if (flags.HasMultipleInRange(Bits::UndedicatedAllocation, Bits::DedicatedAllocation)) {
			Reject("Conflicting allocation policies");
		}
		if (flags.HasMultipleInRange(Bits::MinOffsetAllocation, Bits::FirstFitAllocation)) {
			Reject("Conflicting allocation strategies");
		}
		if (flags.Contains(Bits::AllocationAtUpperAddress) &&
		    flags.Contains(Bits::DedicatedAllocation)) {
			Reject("An upper-stack allocation cannot use dedicated memory");
		}
	}

	/** @brief Checks texture creation flags independently of native device capabilities. */
	void ValidateTextureFlags(ResourceFlags const& flags, auto const& Reject) {
		using Bits = ResourceFlagBits;
		if (flags.Contains(Bits::AccelerationStructure) ||
		    flags.Contains(Bits::AccelerationStructureInput)) {
			Reject("Acceleration structure flags require a buffer");
		}
		ValidateAllocationFlags(flags, Reject);
		if (!flags.Contains(Bits::Texture1D) && !flags.Contains(Bits::Texture2D) &&
		    !flags.Contains(Bits::Texture3D)) {
			Reject("A texture requires a dimension");
		}
		if (flags.HasMultipleInRange(Bits::Texture1D, Bits::Texture3D)) {
			Reject("A texture cannot specify multiple dimensions");
		}
		if (flags.HasMultipleInRange(Bits::Sample1, Bits::Sample64)) {
			Reject("A texture cannot specify multiple sample counts");
		}
	}

	/** @brief Checks the sampler bounds before applying backend-specific filtering limits. */
	void ValidateSamplerDescriptor(SamplerDescriptor const& descriptor, auto const& Reject) {
		if (!std::isfinite(descriptor.min_lod) || !std::isfinite(descriptor.max_lod) ||
		    descriptor.min_lod < 0.0f || descriptor.max_lod < descriptor.min_lod) {
			Reject("Sampler LOD bounds must be finite, nonnegative and ordered");
		}
		if (!descriptor.max_anisotropy) {
			Reject("Sampler anisotropy must be at least one");
		}
	}

	/** @brief Require one mapped format unless the caller defines an untyped representation. */
	template <class Format, std::size_t Count>
	[[nodiscard]] Format SelectTextureFormat(
	    ResourceFlags const& flags,
	    std::array<std::pair<ResourceFlagBits, Format>, Count> const& formats,
	    auto const& Reject,
	    std::optional<Format> untyped = {}
	) {
		std::optional<Format> selected;
		for (auto const& [flag, format] : formats) {
			if (flags.Contains(flag)) {
				if (selected) {
					Reject("A resource cannot specify multiple formats");
				}
				selected = format;
			}
		}
		if (!selected) {
			selected = untyped;
		}
		if (!selected || flags.Contains(ResourceFlagBits::R32G32B32Float)) {
			Reject("A valid texture or typed view format is required");
		}
		return selected.value();
	}

	/** @brief Validates a non-indexed triangle list before querying native build sizes. */
	void ValidateBottomLevelAccelerationStructure(std::uint32_t vertex_count, auto const& Reject) {
		if (!vertex_count || vertex_count % 3u) {
			Reject("A BLAS requires a non-empty list of complete triangles");
		}
	}

#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/** @brief Checks the BLAS references and the two 24-bit fields before packing instances. */
	void ValidateTopLevelAccelerationStructure(
	    std::span<AccelerationStructureInstance const> instances,
	    auto const& Reject
	) {
		if (instances.empty() || !std::in_range<std::uint32_t>(instances.size())) {
			Reject("A TLAS requires a nonzero 32-bit instance count");
		}
		for (auto const& instance : instances) {
			if (!instance.bottom_level) {
				Reject("A TLAS instance requires a nonzero BLAS GPU address");
			}
			if (instance.instance_id >= (1u << 24u) || instance.hit_group_offset >= (1u << 24u)) {
				Reject("TLAS instance IDs and hit group offsets must fit in 24 bits");
			}
		}
	}
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
} // namespace fyuu_rhi
