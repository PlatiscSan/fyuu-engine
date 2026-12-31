#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#endif // !defined(__cpp_lib_modules)

#include <cstdio>

#if !defined(__cpp_lib_modules)
#include <string_view>

#include <print>
#endif // !defined(__cpp_lib_modules)

#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import fyuu_rhi;

namespace {
	std::string_view BackendName(fyuu_rhi::Backend backend) noexcept {
		using fyuu_rhi::Backend;
		switch (backend) {
			case Backend::DirectX12:
				return "Direct3D 12";
			case Backend::Vulkan:
				return "Vulkan";
			case Backend::OpenGL:
				return "OpenGL";
			case Backend::Metal:
				return "Metal";
			case Backend::WebGPU:
				return "WebGPU";
			case Backend::Default:
				return "Default";
		}
		return "Unknown";
	}
} // namespace

int main() {
	bool found_device = false;
	for (auto const backend : fyuu_rhi::EnumerateBackends()) {
		auto const name = BackendName(backend);
		try {
			fyuu_rhi::Instance instance(
			    backend,
			    {.application_name = "EnumerateDevices", .engine_name = "FyuuRHI"}
			);
			auto const devices = instance.EnumeratePhysicalDevices(
			    fyuu_rhi::Instance::PhysicalDeviceOrder::BestPerformance
			);
			std::println("{} adapters: {}", name, devices.size());
			for (auto const& device : devices) {
				std::println("  {}", device.GetInfo().name);
			}
			found_device |= !devices.empty();
		} catch (std::exception const& error) {
			std::println(stderr, "{}: {}", name, error.what());
		}
	}
	return found_device ? 0 : 1;
}
