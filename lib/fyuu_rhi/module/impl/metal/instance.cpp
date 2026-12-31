module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <new>
#include <stdexcept>
#include <utility>

#include <list>
#include <vector>

#include <algorithm>

#include <string>

#include <cstdint>

#include <mutex>

#include <system_error>

#include <optional>

#include <string_view>

#include <filesystem>

#include <source_location>
#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <TargetConditionals.h>
#endif // defined(__APPLE__)

module fyuu_rhi;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :instance_dispatching;
import :cache_directory;
import :metal_shared_handle;
import :metal_instance;

extern "C" {
void* FyuuMetalCreateInstance(std::filesystem::path&& directory, std::vector<void*>&& sinks);
std::uint64_t FyuuMetalGetInstanceID(void* instance) noexcept;
void* FyuuMetalAttachInstance(void* device, void* instance);
void* FyuuMetalCopyInstance(void* registration) noexcept;
std::filesystem::path const* FyuuMetalGetCacheDirectory(void* instance) noexcept;
void FyuuMetalRebindSinks(void* instance, std::vector<void*>&& sinks);
void FyuuMetalWriteLog(
    void* instance,
    int level,
    std::string_view message,
    std::source_location const& location,
    void (*Deliver)(void*, int, std::string_view, std::source_location const&) noexcept
) noexcept;
}

namespace {
	/** @brief Keep identical numeric codes from distinct NSError domains distinguishable. */
	class MetalErrorCategory final : public std::error_category {
		std::string m_domain;

	public:
		explicit MetalErrorCategory(std::string_view domain) : m_domain(domain) {
		}

		[[nodiscard]] char const* name() const noexcept override {
			return m_domain.c_str();
		}

		[[nodiscard]] std::string message(int code) const override {
			return std::format("{} {}", m_domain, code);
		}
	};

	/** @brief Restore the borrowed sink only during synchronous delivery under the instance lock. */
	void DeliverLog(
	    void* sink,
	    int level,
	    std::string_view message,
	    std::source_location const& location
	) noexcept {
		static_cast<fyuu_rhi::log::Sink*>(sink)->Write(
		    static_cast<fyuu_rhi::log::Level>(level),
		    message,
		    location
		);
	}
} // namespace

namespace fyuu_rhi::metal {
	PhysicalDevice::PhysicalDevice(Instance const& instance, NS::SharedPtr<MTL::Device>&& device) :
	    SharedHandle(
	        std::move(device),
	        NS::TransferPtr(
	            static_cast<NS::Object*>(FyuuMetalAttachInstance(device.get(), instance.get()))
	        )
	    ) {
	}

	Instance PhysicalDevice::GetInstance() const {
		auto const registration = GetChild();
		if (!registration) {
			return {};
		}
		auto* instance = FyuuMetalCopyInstance(registration.get());
		if (!instance) {
			throw std::logic_error("Missing Metal physical device instance registration");
		}
		return NS::TransferPtr(static_cast<NS::Object*>(instance));
	}

	NS::SharedPtr<MTL::Device> PhysicalDevice::GetDevice() const noexcept {
		return Get();
	}

	Instance CreateInstance(InstanceDescriptor const& descriptor) {
		auto const sinks = descriptor.sinks;
		for (auto it = sinks.begin(); it != sinks.end(); ++it) {
			if (!*it || std::find(sinks.begin(), it, *it) != it) {
				throw std::invalid_argument("Metal sinks must be non-null and distinct");
			}
		}
		auto* instance = FyuuMetalCreateInstance(
		    cache::PrepareCacheDirectory(descriptor),
		    {sinks.begin(), sinks.end()}
		);
		if (!instance) {
			throw std::bad_alloc{};
		}
		return NS::TransferPtr(static_cast<NS::Object*>(instance));
	}

	std::uint64_t GetInstanceID(Instance const& instance) noexcept {
		return instance ? FyuuMetalGetInstanceID(instance.get()) : 0;
	}

	std::filesystem::path const& GetCacheDirectory(Instance const& instance) noexcept {
		return *FyuuMetalGetCacheDirectory(instance.get());
	}

	void WriteLog(
	    Instance const& instance,
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) noexcept {
		if (instance) {
			FyuuMetalWriteLog(
			    instance.get(),
			    static_cast<int>(level),
			    message,
			    location,
			    DeliverLog
			);
		}
	}

	std::system_error MakeSystemError(NS::Error const* error, std::string_view operation) {
		auto code = std::make_error_code(std::errc::io_error);
		auto message = std::format("{} failed", operation);
		if (error) {
			auto const* domain = error->domain();
			auto const* description = error->localizedDescription();
			auto const* name = domain ? domain->utf8String() : nullptr;
			auto const* detail = description ? description->utf8String() : nullptr;
			std::string_view const domain_name = name ? name : "unknown domain";
			auto const value = error->code();
			if (detail) {
				message = std::format("{} ({})", message, detail);
			}
			if (std::in_range<int>(value)) {
				/** @brief Error codes borrow category addresses even after the instance is gone. */
				static std::mutex s_mutex;
				static std::list<MetalErrorCategory> s_categories;
				std::lock_guard lock(s_mutex);
				auto const it = std::ranges::find(s_categories, domain_name, &MetalErrorCategory::name);
				auto const& category = it == s_categories.end()
				    ? s_categories.emplace_back(domain_name)
				    : *it;
				code = std::error_code(static_cast<int>(value), category);
			} else {
				code = std::make_error_code(std::errc::value_too_large);
				message = std::format("{} ({} {})", message, domain_name, value);
			}
		}
		return std::system_error(code, message);
	}

	[[noreturn]] void LogAndThrow(
	    Instance const& instance,
	    NS::Error const* error,
	    std::string_view operation,
	    std::source_location const& location
	) {
		auto failure = MakeSystemError(error, operation);
		WriteLog(instance, log::Level::Error, failure.what(), location);
		throw failure;
	}
} // namespace fyuu_rhi::metal

namespace fyuu_rhi {
	std::vector<metal::PhysicalDevice> EnumeratePhysicalDevices<
	    metal::Instance>::operator()() const {
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		std::vector<metal::PhysicalDevice> devices;
#if TARGET_OS_OSX
		auto adapters = NS::TransferPtr(MTL::CopyAllDevices());
		if (!adapters) {
			metal::LogAndThrow(instance, nullptr, "MTL::CopyAllDevices");
		}
		auto const count = adapters->count();
		devices.reserve(count);
		for (NS::UInteger i = 0; i < count; ++i) {
			devices.emplace_back(instance, NS::RetainPtr(adapters->object<MTL::Device>(i)));
		}
#else
		auto device = NS::TransferPtr(MTL::CreateSystemDefaultDevice());
		if (device) {
			devices.emplace_back(instance, std::move(device));
		}
#endif // TARGET_OS_OSX
		return devices;
	}

	details::PhysicalDeviceInfo GetInfo<metal::PhysicalDevice>::operator()() const {
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		auto const device = physical_device.GetDevice();
		using Type = details::PhysicalDeviceInfo::Type;
		return {
		    .name = device->name()->utf8String(),
		    .type = device->hasUnifiedMemory() ? Type::IntegratedGPU : Type::DiscreteGPU
		};
	}

	details::PhysicalDeviceCapabilities GetCapabilities<
	    metal::PhysicalDevice>::operator()() const noexcept {
		return {};
	}

	std::optional<details::MeshShaderLimits> GetMeshShaderLimits<
	    metal::PhysicalDevice>::operator()() const noexcept {
		return std::nullopt;
	}

	void RebindSinks<metal::Instance>::operator()(std::span<log::Sink* const> sinks) const {
		for (auto it = sinks.begin(); it != sinks.end(); ++it) {
			if (!*it || std::find(sinks.begin(), it, *it) != it) {
				throw std::invalid_argument("Metal sinks must be non-null and distinct");
			}
		}
		FyuuMetalRebindSinks(instance.get(), {sinks.begin(), sinks.end()});
	}
} // namespace fyuu_rhi
#endif // defined(__APPLE__)
