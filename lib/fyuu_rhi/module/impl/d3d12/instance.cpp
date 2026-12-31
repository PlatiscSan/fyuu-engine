module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <string>

#include <mutex>

#include <shared_mutex>

#include <optional>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#include <boost/locale/encoding_utf.hpp>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :cache_directory;
import :instance_dispatching;
import :d3d12_utility;
import :d3d12_instance;

namespace {
	/** @brief The factory and its devices share this system through COM private data. */
	class SinkSystem final : public Microsoft::WRL::RuntimeClass<
	                             Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
	                             fyuu_rhi::d3d12::ISinkSystem> {
	private:
		struct Binding {
			ID3D12Device const* device;
			fyuu_rhi::log::Sink* sink;
		};

		std::shared_mutex m_mutex;
		std::vector<Binding> m_bindings;

		HRESULT STDMETHODCALLTYPE ReplaceSinks(
		    ID3D12Device const* device,
		    std::span<fyuu_rhi::log::Sink* const> sinks
		) noexcept override {
			try {
				for (auto it = sinks.begin(); it != sinks.end(); ++it) {
					if (!*it || std::find(sinks.begin(), it, *it) != it) {
						return E_INVALIDARG;
					}
				}
				std::unique_lock lock(m_mutex);
				auto const retained = m_bindings.size() -
				    static_cast<std::size_t>(
				                          std::ranges::count(m_bindings, device, &Binding::device)
				    );
				if (sinks.size() > m_bindings.max_size() - retained) {
					return E_OUTOFMEMORY;
				}
				m_bindings.reserve(retained + sinks.size());
				std::erase_if(m_bindings, [device](Binding const& entry) {
					return entry.device == device;
				});
				for (auto* sink : sinks) {
					m_bindings.push_back({device, sink});
				}
				return S_OK;
			} catch (std::bad_alloc const&) {
				return E_OUTOFMEMORY;
			} catch (...) {
				return E_FAIL;
			}
		}

		void STDMETHODCALLTYPE Unbind(ID3D12Device const* device) noexcept override {
			std::unique_lock lock(m_mutex);
			std::erase_if(m_bindings, [device](Binding const& entry) {
				return entry.device == device;
			});
		}

		void STDMETHODCALLTYPE WriteLog(
		    ID3D12Device const* device,
		    fyuu_rhi::log::Level level,
		    std::string_view message,
		    std::source_location const& location
		) noexcept override {
			std::shared_lock lock(m_mutex);
			for (auto const& entry : m_bindings) {
				if (entry.device == device) {
					entry.sink->Write(level, message, location);
				}
			}
		}

		void STDMETHODCALLTYPE WriteLog(
		    ID3D12Device const* device,
		    HRESULT result,
		    std::source_location const& location
		) noexcept override {
			try {
				WriteLog(
				    device,
				    fyuu_rhi::log::Level::Error,
				    fyuu_rhi::d3d12::FromCOMError(result).what(),
				    location
				);
			} catch (...) {
				/// @brief Keep diagnostic conversion failures inside the COM boundary.
			}
		}
	};

	/** @brief Attaches the sink system with its initial instance sinks. */
	void AttachSinkSystem(IDXGIFactory2* factory, std::span<fyuu_rhi::log::Sink* const> sinks) {
		Microsoft::WRL::ComPtr<fyuu_rhi::d3d12::ISinkSystem> system =
		    Microsoft::WRL::Make<SinkSystem>();
		if (!system) {
			throw std::bad_alloc{};
		}
		system->Rebind(nullptr, sinks);
		if (HRESULT const hr = factory->SetPrivateDataInterface(
		        __uuidof(fyuu_rhi::d3d12::ISinkSystem),
		        system.Get()
		    );
		    FAILED(hr)) {
			/// @brief The factory cannot supply the sink system until attachment succeeds.
			auto error = fyuu_rhi::d3d12::FromCOMError(hr);
			system->WriteLog(nullptr, fyuu_rhi::log::Level::Error, error.what());
			throw error;
		}
	}

	/// @brief DXGI private data key for the resolved instance cache directory.
	constexpr GUID s_cache_directory_key =
	    fyuu_rhi::d3d12::GenerateGUID("fyuu_rhi.d3d12.cache_directory");

	void AttachCacheDirectory(IDXGIFactory2* factory, std::filesystem::path const& directory) {
		auto const& text = directory.native();
		fyuu_rhi::d3d12::ThrowIfFailed(factory->SetPrivateData(
		    s_cache_directory_key,
		    static_cast<UINT>(text.size() * sizeof(wchar_t)),
		    text.data()
		));
	}
} // namespace

namespace fyuu_rhi::d3d12 {
	void InstanceWriteLog(
	    IDXGIFactory2* factory,
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) noexcept {
		Microsoft::WRL::ComPtr<IUnknown> data;
		UINT size = sizeof(IUnknown*);
		Microsoft::WRL::ComPtr<ISinkSystem> system;
		if (SUCCEEDED(factory->GetPrivateData(__uuidof(ISinkSystem), &size, data.GetAddressOf())) &&
		    data && SUCCEEDED(data.As(&system))) {
			system->WriteLog(nullptr, level, message, location);
		}
	}

	[[noreturn]] void InstanceLogAndThrow(
	    IDXGIFactory2* factory,
	    HRESULT result,
	    std::string_view operation,
	    std::source_location const& location
	) {
		auto error = FromCOMError(result);
		InstanceWriteLog(
		    factory,
		    log::Level::Error,
		    std::format(
		        "{} (HRESULT {:#010x}): {}",
		        operation,
		        static_cast<UINT>(result),
		        error.what()
		    ),
		    location
		);
		throw error;
	}

	/** @brief Adopts the reference returned by DXGI and checks the stored interface. */
	Microsoft::WRL::ComPtr<ISinkSystem> GetSinkSystem(IDXGIFactory2* factory) {
		Microsoft::WRL::ComPtr<IUnknown> data;
		UINT size = sizeof(IUnknown*);
		ThrowIfFailed(factory->GetPrivateData(__uuidof(ISinkSystem), &size, data.GetAddressOf()));
		Microsoft::WRL::ComPtr<ISinkSystem> system;
		ThrowIfFailed(data.As(&system));
		return system;
	}
} // namespace fyuu_rhi::d3d12

namespace fyuu_rhi {
	std::vector<d3d12::PhysicalDevice> EnumeratePhysicalDevices<
	    d3d12::Instance>::operator()() const {
		std::vector<d3d12::PhysicalDevice> adapters;
		d3d12::PhysicalDevice adapter;
		UINT index = 0;
		HRESULT enumeration_result = S_OK;
		while (enumeration_result != DXGI_ERROR_NOT_FOUND) {
			enumeration_result = instance->EnumAdapters1(index++, &adapter);
			if (enumeration_result == DXGI_ERROR_NOT_FOUND) {
				continue;
			}
			if (FAILED(enumeration_result)) {
				d3d12::InstanceLogAndThrow(instance.Get(), enumeration_result, "EnumAdapters1");
			}

			DXGI_ADAPTER_DESC1 description{};
			HRESULT const description_result = adapter->GetDesc1(&description);
			if (SUCCEEDED(description_result)) {
				auto const name = boost::locale::conv::utf_to_utf<char>(description.Description);
				d3d12::InstanceWriteLog(
				    instance.Get(),
				    log::Level::Info,
				    std::format(
				        "Enumerated D3D12 adapter '{}' (vendor 0x{:04X}, device 0x{:04X})",
				        name,
				        description.VendorId,
				        description.DeviceId
				    )
				);
			} else {
				d3d12::InstanceWriteLog(
				    instance.Get(),
				    log::Level::Warning,
				    std::format(
				        "IDXGIAdapter1::GetDesc1 failed for adapter {}: {}",
				        index - 1,
				        d3d12::FromCOMError(description_result).what()
				    )
				);
			}

			HRESULT const attach_result =
			    adapter->SetPrivateDataInterface(__uuidof(IDXGIFactory2), instance.Get());
			if (FAILED(attach_result)) {
				d3d12::InstanceLogAndThrow(
				    instance.Get(),
				    attach_result,
				    "SetPrivateDataInterface"
				);
			}
			adapters.push_back(std::move(adapter));
		}
		d3d12::InstanceWriteLog(
		    instance.Get(),
		    log::Level::Info,
		    std::format("D3D12 adapter enumeration completed with {} adapter(s)", adapters.size())
		);
		return adapters;
	}
} // namespace fyuu_rhi

namespace fyuu_rhi::d3d12 {
	[[nodiscard]] std::filesystem::path GetCacheDirectory(IDXGIFactory2* factory) {
		UINT bytes{};
		ThrowIfFailed(factory->GetPrivateData(s_cache_directory_key, &bytes, nullptr));
		if (bytes == 0 || bytes % sizeof(wchar_t) != 0) {
			throw std::runtime_error("Invalid DXGI cache directory");
		}
		std::wstring text(bytes / sizeof(wchar_t), L'\0');
		ThrowIfFailed(factory->GetPrivateData(s_cache_directory_key, &bytes, text.data()));
		return std::filesystem::path(std::move(text));
	}

	void ISinkSystem::Rebind(ID3D12Device const* device, std::span<log::Sink* const> sinks) {
		ThrowIfFailed(ReplaceSinks(device, sinks));
	}

	[[nodiscard]] Instance CreateInstance(InstanceDescriptor const& descriptor) {
#if !defined(NDEBUG)
		InitializeDebugLayer();
		constexpr UINT flags = DXGI_CREATE_FACTORY_DEBUG;
#else
		constexpr UINT flags = 0;
#endif // !defined(NDEBUG)
		Instance factory;
		ThrowIfFailed(CreateDXGIFactory2(flags, IID_PPV_ARGS(&factory)));
		AttachSinkSystem(factory.Get(), descriptor.sinks);
		AttachCacheDirectory(factory.Get(), cache::PrepareCacheDirectory(descriptor));
#if !defined(NDEBUG)
		constexpr std::string_view message =
		    "D3D12 instance created with debug layer, GPU-based validation, and DRED enabled";
#else
		constexpr std::string_view message = "D3D12 instance created";
#endif // !defined(NDEBUG)
		InstanceWriteLog(factory.Get(), log::Level::Info, message);
		return factory;
	}
} // namespace fyuu_rhi::d3d12

namespace {
	/** @brief Probes only the requested adapter. A null adapter would select the system default. */
	Microsoft::WRL::ComPtr<ID3D12Device> OpenFeatureDevice(IDXGIAdapter1* adapter) {
		Microsoft::WRL::ComPtr<ID3D12Device> device;
		if (!adapter ||
		    FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
			return {};
		}
		return device;
	}
} // namespace

namespace fyuu_rhi {
	void RebindSinks<d3d12::Instance>::operator()(std::span<log::Sink* const> sinks) const {
		if (!instance) {
			throw std::logic_error("Cannot rebind sinks on an empty D3D12 instance");
		}
		if (sinks.empty()) {
			d3d12::GetSinkSystem(instance.Get())->Unbind(nullptr);
			return;
		}
		d3d12::GetSinkSystem(instance.Get())->Rebind(nullptr, sinks);
	}

	details::PhysicalDeviceInfo GetInfo<d3d12::PhysicalDevice>::operator()() const {
		if (!physical_device) {
			return {};
		}
		DXGI_ADAPTER_DESC1 desc{};
		if (HRESULT const hr = physical_device->GetDesc1(&desc); FAILED(hr)) {
			d3d12::Instance factory;
			UINT size = sizeof(IDXGIFactory2*);
			d3d12::ThrowIfFailed(physical_device->GetPrivateData(
			    __uuidof(IDXGIFactory2),
			    &size,
			    factory.GetAddressOf()
			));
			d3d12::InstanceLogAndThrow(factory.Get(), hr, "GetDesc1");
		}
		using Type = details::PhysicalDeviceInfo::Type;
		auto const type = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) ? Type::CPU :
		    desc.DedicatedVideoMemory != 0                          ? Type::DiscreteGPU :
		                                                              Type::IntegratedGPU;
		return {
		    .name = boost::locale::conv::utf_to_utf<char>(desc.Description),
		    .vendor_id = desc.VendorId,
		    .device_id = desc.DeviceId,
		    .dedicated_memory = desc.DedicatedVideoMemory,
		    .type = type
		};
	}

	details::PhysicalDeviceCapabilities GetCapabilities<d3d12::PhysicalDevice>::operator()() const {
		auto device = OpenFeatureDevice(physical_device.Get());
		if (!device) {
			return {};
		}
		Microsoft::WRL::ComPtr<ID3D12Device2> mesh_device;
		Microsoft::WRL::ComPtr<ID3D12Device5> ray_device;
		bool const mesh =
		    d3d12::SupportsMeshShaderTier(device.Get()) && SUCCEEDED(device.As(&mesh_device));
		bool const ray =
		    d3d12::SupportsRayTracingTier(device.Get()) && SUCCEEDED(device.As(&ray_device));
		Microsoft::WRL::ComPtr<IDXGIOutput> output;
		return {
		    .mesh_shader = mesh,
		    .task_shader = mesh,
		    .ray_tracing_pipeline = ray,
		    .acceleration_structure = ray,
		    .exclusive_fullscreen = physical_device->EnumOutputs(0, &output) == S_OK
		};
	}

	std::optional<details::MeshShaderLimits> GetMeshShaderLimits<
	    d3d12::PhysicalDevice>::operator()() const {
		auto device = OpenFeatureDevice(physical_device.Get());
		Microsoft::WRL::ComPtr<ID3D12Device2> mesh_device;
		if (!device || !d3d12::SupportsMeshShaderTier(device.Get()) ||
		    FAILED(device.As(&mesh_device))) {
			return std::nullopt;
		}

		/** @brief Tier 1 counts the amplification payload against both stages' shared memory. */
		constexpr auto mesh_shared = 28u * 1024u;
		constexpr auto task_shared = 32u * 1024u;
		return details::MeshShaderLimits{
		    .work_group = {128u, {128u, 128u, 128u}, mesh_shared},
		    .max_output_vertices = 256u,
		    .max_output_primitives = 256u,
		    .max_output_memory_size = 32u * 1024u,
		    .max_payload_and_shared_memory_size = mesh_shared,
		    .max_payload_and_output_memory_size = 47u * 1024u,
		    .task = details::TaskShaderLimits{
		        .work_group = {128u, {128u, 128u, 128u}, task_shared},
		        .max_payload_size = 16u * 1024u,
		        .max_payload_and_shared_memory_size = task_shared
		    }
		};
	}
} // namespace fyuu_rhi
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
