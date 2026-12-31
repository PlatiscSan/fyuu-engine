module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <mutex>

#include <shared_mutex>

#include <system_error>

#include <string_view>

#include <source_location>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#endif // defined(__APPLE__)

module fyuu_rhi;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :execution;
import :instance_dispatching;
import :metal_shared_handle;
import :metal_instance;
import :metal_logical_device;

namespace fyuu_rhi::metal {
	NS::SharedPtr<MTL::Device> LogicalDevice::GetDevice() const noexcept {
		return *this ? NS::RetainPtr((*this)->device()) : NS::SharedPtr<MTL::Device>{};
	}

	NS::SharedPtr<MTL::CommandQueue> LogicalDevice::GetQueue(execution::QueueType type) const {
		switch (type) {
			case execution::QueueType::Graphics:
				return Get();
			case execution::QueueType::Compute:
				return GetChild().compute;
			case execution::QueueType::Transfer:
				return GetChild().transfer;
			default:
				throw std::invalid_argument("Unsupported Metal command queue");
		}
	}

	Instance LogicalDevice::GetInstance() const noexcept {
		return *this ? GetHeader().instance : Instance{};
	}

	void LogicalDevice::RebindSinks(std::span<log::Sink* const> sinks) {
		if (!*this) {
			throw std::logic_error("Cannot rebind sinks on an empty Metal logical device");
		}
		for (auto it = sinks.begin(); it != sinks.end(); ++it) {
			if (!*it || std::find(sinks.begin(), it, *it) != it) {
				throw std::invalid_argument("Metal sinks must be non-null and distinct");
			}
		}
		std::vector<log::Sink*> replacement(sinks.begin(), sinks.end());
		auto& header = GetHeader();
		std::unique_lock lock(header.mutex);
		header.sinks.swap(replacement);
	}

	[[noreturn]] void LogicalDevice::LogAndThrow(
	    NS::Error const* error,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		auto failure = MakeSystemError(error, operation);
		WriteLog(log::Level::Error, failure.what(), location);
		throw failure;
	}

	void LogicalDevice::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		if (!*this) {
			return;
		}
		auto const& header = GetHeader();
		std::shared_lock lock(header.mutex);
		for (auto* sink : header.sinks) {
			sink->Write(level, message, location);
		}
	}
} // namespace fyuu_rhi::metal

namespace fyuu_rhi {
	metal::LogicalDevice CreateLogicalDevice<metal::PhysicalDevice>::operator()(
	    std::span<log::Sink* const> sinks
	) const {
		for (auto it = sinks.begin(); it != sinks.end(); ++it) {
			if (!*it || std::find(sinks.begin(), it, *it) != it) {
				throw std::invalid_argument("Metal sinks must be non-null and distinct");
			}
		}
		auto const device = physical_device.GetDevice();
		if (!device) {
			throw std::logic_error(
			    "Cannot create a logical device from an empty Metal physical device"
			);
		}
		auto instance = physical_device.GetInstance();
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		auto queue = NS::TransferPtr(device->newCommandQueue(256));
		auto compute = NS::TransferPtr(device->newCommandQueue(256));
		auto transfer = NS::TransferPtr(device->newCommandQueue(256));
		if (!queue || !compute || !transfer) {
			metal::LogAndThrow(instance, nullptr, "MTL::Device::newCommandQueue");
		}
		return metal::LogicalDevice{
		    std::move(queue),
		    metal::LogicalDeviceChild{std::move(compute), std::move(transfer)},
		    std::move(instance),
		    std::vector<log::Sink*>(sinks.begin(), sinks.end())
		};
	}

	void RebindSinks<metal::LogicalDevice>::operator()(std::span<log::Sink* const> sinks) const {
		native.RebindSinks(sinks);
	}
} // namespace fyuu_rhi
#endif // defined(__APPLE__)
