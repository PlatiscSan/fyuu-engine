module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <vector>

#include <cstdint>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:pipeline_dispatch;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :pipeline;

namespace fyuu_rhi {

	/** @brief Rejects a native alternative without resource-group support. */
	template <class NativePipeline>
	PipelineResourceGroup CreatePipelineResourceGroup(
	    NativePipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
	) {
		throw std::runtime_error("Pipeline resource group creation is not implemented for this backend");
	}

	template <class NativePipeline>
	struct PipelineBindings {
		NativePipeline* native;

		std::vector<pipeline::BindingMetadata> operator()() const {
			throw std::runtime_error(
				"Pipeline binding reflection is not implemented for this backend"
			);
		}
	};

} // namespace fyuu_rhi
