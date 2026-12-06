module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <limits>
#include <cstdint>

#include <mutex>

#include <string_view>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <d3d12.h>
#include <wrl.h>
#endif // defined(_WIN32)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_device_removal_tracker;
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :log;
import :d3d12_utility;

namespace {

	void LogD3D12Message(
	    D3D12_MESSAGE_CATEGORY category,
	    D3D12_MESSAGE_SEVERITY severity,
	    D3D12_MESSAGE_ID identifier,
	    LPCSTR description,
	    void* user_data
	) {
		auto message = std::format(
		    "D3D12[category={}, id={}]: {}",
		    static_cast<std::uint32_t>(category),
		    static_cast<std::uint32_t>(identifier),
		    description ? description : ""
		);
		auto* slot = static_cast<fyuu_rhi::log::Logger const*>(user_data);
		if (slot) {
			switch (severity) {
				case D3D12_MESSAGE_SEVERITY_CORRUPTION:
					slot->Fatal(message);
					break;
				case D3D12_MESSAGE_SEVERITY_ERROR:
					slot->Error(message);
					break;
				case D3D12_MESSAGE_SEVERITY_WARNING:
					slot->Warning(message);
					break;
				case D3D12_MESSAGE_SEVERITY_INFO:
					slot->Info(message);
					break;
				case D3D12_MESSAGE_SEVERITY_MESSAGE:
					slot->Debug(message);
					break;
			}
		}
	}

	/** @brief Emits one record for @p log_handle through the registered slot. */
	void WriteLog(void* log_handle, fyuu_rhi::log::Level level, std::string_view message) noexcept {
		fyuu_rhi::log::WriteLogger(log_handle, level, message);
	}

	void LogBreadcrumbs(ID3D12DeviceRemovedExtendedData* dred, void* log_handle) noexcept {
		D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT output{};
		if (FAILED(dred->GetAutoBreadcrumbsOutput(&output))) {
			WriteLog(
			    log_handle, fyuu_rhi::log::Level::Error,
			    "D3D12 DRED failed to query automatic breadcrumbs"
			);
			return;
		}
		for (auto node = output.pHeadAutoBreadcrumbNode; node; node = node->pNext) {
			auto completed = node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0u;
			WriteLog(
			    log_handle, fyuu_rhi::log::Level::Fatal,
			    std::format(
			        "D3D12 DRED breadcrumb: queue='{}', list='{}', completed={}/{}",
			        node->pCommandQueueDebugNameA ? node->pCommandQueueDebugNameA : "[unnamed]",
			        node->pCommandListDebugNameA ? node->pCommandListDebugNameA : "[unnamed]",
			        completed,
			        node->BreadcrumbCount
			    )
			);
			if (node->pCommandHistory && completed < node->BreadcrumbCount) {
				WriteLog(
				    log_handle, fyuu_rhi::log::Level::Fatal,
				    std::format(
				        "D3D12 DRED failing operation: {}",
				        static_cast<std::uint32_t>(node->pCommandHistory[completed])
				    )
				);
			}
		}
	}

	void LogAllocations(
	    std::string_view label,
	    D3D12_DRED_ALLOCATION_NODE const* allocation,
	    void* log_handle
	) noexcept {
		for (auto node = allocation; node; node = node->pNext) {
			WriteLog(
			    log_handle, fyuu_rhi::log::Level::Fatal,
			    std::format(
			        "D3D12 DRED {} allocation: name='{}', type={}",
			        label,
			        node->ObjectNameA ? node->ObjectNameA : "[unnamed]",
			        static_cast<std::uint32_t>(node->AllocationType)
			    )
			);
		}
	}

	void LogPageFault(ID3D12DeviceRemovedExtendedData* dred, void* log_handle) noexcept {
		D3D12_DRED_PAGE_FAULT_OUTPUT output{};
		if (FAILED(dred->GetPageFaultAllocationOutput(&output))) {
			WriteLog(log_handle, fyuu_rhi::log::Level::Error, "D3D12 DRED failed to query page-fault data");
			return;
		}
		WriteLog(
		    log_handle, fyuu_rhi::log::Level::Fatal,
		    std::format("D3D12 DRED page fault at GPU virtual address 0x{:X}", output.PageFaultVA)
		);
		LogAllocations("existing", output.pHeadExistingAllocationNode, log_handle);
		LogAllocations("recently freed", output.pHeadRecentFreedAllocationNode, log_handle);
	}

	/// Names the removal reason and dumps what the DRED settings captured.
	///
	/// Called by whichever path detected the removal, in the order the D3D12
	/// documentation prescribes: detection first, diagnosis second. DRED reports
	/// nothing on its own, so nothing here participates in detecting a removal.
	void LogDeviceRemoval(ID3D12Device* device, void* log_handle) noexcept {
		auto reason = device->GetDeviceRemovedReason();
		if (reason == S_OK) {
			return;
		}
		WriteLog(
		    log_handle, fyuu_rhi::log::Level::Fatal,
		    std::format(
		        "D3D12 device removed with HRESULT 0x{:08X}",
		        static_cast<std::uint32_t>(reason)
		    )
		);
		Microsoft::WRL::ComPtr<ID3D12DeviceRemovedExtendedData> dred;
		if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dred)))) {
			WriteLog(
			    log_handle, fyuu_rhi::log::Level::Error,
			    "D3D12 DRED is unavailable for the removed device"
			);
			return;
		}
		LogBreadcrumbs(dred.Get(), log_handle);
		LogPageFault(dred.Get(), log_handle);
	}

	Microsoft::WRL::ComPtr<ID3D12InfoQueue1> AsInfoQueue(
	    Microsoft::WRL::ComPtr<ID3D12Device> const& device,
	    void* log_handle
	) noexcept {
		Microsoft::WRL::ComPtr<ID3D12InfoQueue1> result;
#if !defined(NDEBUG)
		if (FAILED(device.As(&result))) {
			WriteLog(
			    log_handle, fyuu_rhi::log::Level::Warning,
			    "D3D12 debug-message logging is unavailable"
			);
		}
#endif // !defined(NDEBUG)
		return result;
	}

	DWORD RegisterMessageCallback(
	    Microsoft::WRL::ComPtr<ID3D12InfoQueue1> const& info_queue,
	    void* log_handle
	) noexcept {
		if (!info_queue) {
			return 0u;
		}
		DWORD result = 0u;
		if (FAILED(info_queue->RegisterMessageCallback(
		        LogD3D12Message,
		        D3D12_MESSAGE_CALLBACK_FLAG_NONE,
		        log_handle,
		        &result
		    ))) {
			fyuu_rhi::log::WriteLogger(
			    log_handle, fyuu_rhi::log::Level::Warning,
			    "D3D12 failed to register its debug-message callback"
			);
			return 0u;
		}
		return result;
	}

} // namespace

namespace fyuu_rhi::d3d12 {

	/// @brief Device metadata key carrying the log handle the removal path reports through.
	constexpr GUID LogHandleKey{0x2a13e5f0, 0x6c1d, 0x4b7e, {0x9d, 0x51, 0x0c, 0x2f, 0x4a, 0x8e, 0x11, 0x63}};

	/**
	 * @brief Reports device removal once across queues using native device-owned metadata.
	 * @note No pointer into a movable LogicalDevice is retained. The mutex serializes
	 * the native metadata update; diagnosis and logging happen after releasing it.
	 */
	void ReportDeviceRemoval(ID3D12Device* device) noexcept {
		static constexpr GUID reported_key{0x76bcb59e, 0xec38, 0x4d60, {0xa2, 0x6a, 0xa5, 0xa8, 0xb2, 0x68, 0xb3, 0x04}};
		static std::mutex mutex;
		void* log_handle = nullptr;
		UINT handle_size = sizeof(log_handle);
		(void)device->GetPrivateData(LogHandleKey, &handle_size, &log_handle);
		HRESULT saved;
		{
			std::lock_guard lock(mutex);
			BOOL reported = FALSE;
			UINT size = sizeof(reported);
			if (SUCCEEDED(device->GetPrivateData(reported_key, &size, &reported)) && reported) {
				return;
			}
			reported = TRUE;
			saved = device->SetPrivateData(reported_key, sizeof(reported), &reported);
		}
		if (FAILED(saved)) {
			WriteLog(
			    log_handle, fyuu_rhi::log::Level::Warning,
			    "D3D12 could not retain the device-removal diagnosis marker"
			);
		}
		LogDeviceRemoval(device, log_handle);
	}

	/** @brief Publishes @p log_handle on the device so removal diagnosis can find it. */
	void* StoreLogHandle(
	    Microsoft::WRL::ComPtr<ID3D12Device> const& device,
	    void* log_handle
	) noexcept {
		if (log_handle) {
			(void)device->SetPrivateData(LogHandleKey, sizeof(log_handle), &log_handle);
		}
		return log_handle;
	}

	class DeviceRemovalTracker {
	private:
		Microsoft::WRL::ComPtr<ID3D12Device> m_device;
		void* m_log_handle;
		DWORD m_callback_cookie;

	public:
		explicit DeviceRemovalTracker(
		    Microsoft::WRL::ComPtr<ID3D12Device> const& device,
		    void* log_handle
		) :
		    m_device(device),
		    m_log_handle(StoreLogHandle(m_device, log_handle)),
		    m_callback_cookie(RegisterMessageCallback(AsInfoQueue(m_device, m_log_handle), m_log_handle)) {
		}

		DeviceRemovalTracker(DeviceRemovalTracker const&) = delete;
		DeviceRemovalTracker& operator=(DeviceRemovalTracker const&) = delete;

		DeviceRemovalTracker(DeviceRemovalTracker&& other) noexcept :
		    m_device(std::move(other.m_device)),
		    m_callback_cookie(std::exchange(other.m_callback_cookie, 0u)) {
		}

		DeviceRemovalTracker& operator=(DeviceRemovalTracker&& other) noexcept {
			if (this != &other) {
				if (m_callback_cookie != 0u) {
					AsInfoQueue(m_device, nullptr)->UnregisterMessageCallback(m_callback_cookie);
				}
				m_device = std::move(other.m_device);
				m_callback_cookie = std::exchange(other.m_callback_cookie, 0u);
			}
			return *this;
		}

		~DeviceRemovalTracker() noexcept {
			if (m_callback_cookie != 0u) {
				AsInfoQueue(m_device, nullptr)->UnregisterMessageCallback(m_callback_cookie);
			}
		}

		Microsoft::WRL::ComPtr<ID3D12Device> GetDevice() const noexcept {
			return m_device;
		}

	};

} // namespace fyuu_rhi::d3d12
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__)
