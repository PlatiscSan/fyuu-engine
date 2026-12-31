module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__cpp_lib_modules)
#include <vector>

#include <optional>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_instance;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :instance_dispatching;

namespace fyuu_rhi::d3d12 {
	using Instance = Microsoft::WRL::ComPtr<IDXGIFactory2>;
	using PhysicalDevice = Microsoft::WRL::ComPtr<IDXGIAdapter1>;

	[[nodiscard]] std::filesystem::path GetCacheDirectory(IDXGIFactory2* factory);

	/** @brief Private COM interface and DXGI key for instance and device diagnostics. */
	class __declspec(uuid("31D632A6-3F3F-4696-9F8D-683F3FB17F1A")) ISinkSystem : public IUnknown {
	private:
		virtual HRESULT STDMETHODCALLTYPE
		ReplaceSinks(ID3D12Device const* device, std::span<log::Sink* const> sinks) noexcept = 0;

	public:
		/** @brief Writes to the selected source without calling back into D3D12. Null selects the instance. */
		virtual void STDMETHODCALLTYPE WriteLog(
		    ID3D12Device const* device,
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) noexcept = 0;

		/** @brief Writes the HRESULT diagnostic to the selected source. */
		virtual void STDMETHODCALLTYPE WriteLog(
		    ID3D12Device const* device,
		    HRESULT result,
		    std::source_location const& location = std::source_location::current()
		) noexcept = 0;

		/** @brief Waits for ongoing writes before clearing one source's sinks. */
		virtual void STDMETHODCALLTYPE Unbind(ID3D12Device const* device) noexcept = 0;

		/** @brief Replaces the sinks of one source. Null selects the factory.
		 * @note The device pointer is used only as a key. Unbind it before releasing the device.
		 * @note Sink callbacks must not reenter this system.
		 */
		void Rebind(ID3D12Device const* device, std::span<log::Sink* const> sinks);
	};

	/** @brief Writes a diagnostic to the DXGI instance sinks. */
	void InstanceWriteLog(
	    IDXGIFactory2* factory,
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location = std::source_location::current()
	) noexcept;

	/** @brief Reports a failed instance operation and throws its COM error. */
	[[noreturn]] void InstanceLogAndThrow(
	    IDXGIFactory2* factory,
	    HRESULT result,
	    std::string_view operation,
	    std::source_location const& location = std::source_location::current()
	);

	/** @brief Returns the sink system associated with the factory. */
	Microsoft::WRL::ComPtr<ISinkSystem> GetSinkSystem(IDXGIFactory2* factory);

	/** @brief Attaches the host sinks to a new DXGI factory before enumerating adapters. */
	[[nodiscard]] Instance CreateInstance(InstanceDescriptor const& descriptor);
} // namespace fyuu_rhi::d3d12

namespace fyuu_rhi {
	template <> struct EnumeratePhysicalDevices<d3d12::Instance> {
		d3d12::Instance const& instance;

		[[nodiscard]] std::vector<d3d12::PhysicalDevice> operator()() const;
	};

	template <> struct RebindSinks<d3d12::Instance> {
		d3d12::Instance& instance;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	template <> struct GetInfo<d3d12::PhysicalDevice> {
		d3d12::PhysicalDevice const& physical_device;

		details::PhysicalDeviceInfo operator()() const;
	};

	template <> struct GetCapabilities<d3d12::PhysicalDevice> {
		d3d12::PhysicalDevice const& physical_device;

		details::PhysicalDeviceCapabilities operator()() const;
	};

	template <> struct GetMeshShaderLimits<d3d12::PhysicalDevice> {
		d3d12::PhysicalDevice const& physical_device;

		std::optional<details::MeshShaderLimits> operator()() const;
	};
} // namespace fyuu_rhi
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
