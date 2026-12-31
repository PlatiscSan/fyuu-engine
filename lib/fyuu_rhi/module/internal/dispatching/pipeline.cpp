module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <cstdint>

#include <string_view>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:pipeline_dispatching;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :pipeline;
import :pipeline_validation;

namespace fyuu_rhi {
	/** @brief Reflects the selected native pipeline on each request. */
	template <class NativePipeline> struct GetGlobalVariables {
		NativePipeline const& pipeline;

		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> operator()() const {
			return pipeline.GetGlobalVariables();
		}
	};

	template <> struct GetGlobalVariables<DummyPipeline> {
		DummyPipeline const& pipeline;

		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> operator()() const {
			return {};
		}
	};

	/** @brief Creates a native builder with the caller-provided group name. */
	template <class NativePipeline> struct CreateResourceGroupBuilder {
		NativePipeline& pipeline;

		[[nodiscard]] auto operator()(std::string_view name) const {
			return pipeline.CreateResourceGroupBuilder(name);
		}
	};

	template <> struct CreateResourceGroupBuilder<DummyPipeline> {
		DummyPipeline& pipeline;

		[[nodiscard]] DummyResourceGroupBuilder operator()(std::string_view) const noexcept {
			return {};
		}
	};

	/** @brief Unmatched buffer bindings leave the builder unchanged. */
	template <class NativeBuilder, class NativeResource> struct BindBuffer {
		NativeBuilder& builder;

		DummyResourceGroupBuilder operator()(
		    std::string_view,
		    NativeResource const&,
		    std::size_t,
		    std::size_t,
		    std::uint32_t
		) const noexcept {
			return {};
		}
	};

	/** @brief Unmatched view bindings leave the builder unchanged. */
	template <class NativeBuilder, class NativeView> struct BindView {
		NativeBuilder& builder;

		DummyResourceGroupBuilder operator()(
		    std::string_view,
		    NativeView const&,
		    std::uint32_t
		) const noexcept {
			return {};
		}
	};

	/** @brief Unmatched sampler bindings leave the builder unchanged. */
	template <class NativeBuilder, class NativeSampler> struct BindSampler {
		NativeBuilder& builder;

		DummyResourceGroupBuilder operator()(
		    std::string_view,
		    NativeSampler const&,
		    std::uint32_t
		) const noexcept {
			return {};
		}
	};

	/** @brief Unmatched view and sampler bindings leave the builder unchanged. */
	template <class NativeBuilder, class NativeView, class NativeSampler> struct BindCombined {
		NativeBuilder& builder;

		DummyResourceGroupBuilder operator()(
		    std::string_view,
		    NativeView const&,
		    NativeSampler const&,
		    std::uint32_t
		) const noexcept {
			return {};
		}
	};

	/** @brief Unmatched acceleration structure bindings leave the builder unchanged. */
	template <class NativeBuilder, class NativeResource> struct BindAccelerationStructure {
		NativeBuilder& builder;

		DummyResourceGroupBuilder operator()(
		    std::string_view,
		    NativeResource const&,
		    std::uint32_t
		) const noexcept {
			return {};
		}
	};

	/** @brief Builders without a backend specialization produce a dummy group. */
	template <class NativeBuilder> struct BuildResourceGroup {
		NativeBuilder& builder;

		[[nodiscard]] DummyResourceGroup operator()() const noexcept {
			return {};
		}
	};

	/** @brief Groups without a backend specialization have no name. */
	template <class NativeGroup> struct GetResourceGroupName {
		NativeGroup const& group;

		[[nodiscard]] std::string_view operator()() const noexcept {
			return {};
		}
	};
} // namespace fyuu_rhi
