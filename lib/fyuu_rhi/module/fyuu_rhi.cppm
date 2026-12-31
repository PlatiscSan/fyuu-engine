module;
#include <version>

export module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

export import :core;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
export import :storage_layout;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
export import :instance;
export import :resource;
export import :pipeline;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
export import :logical_device;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
export import :execution;
export import plastic;
