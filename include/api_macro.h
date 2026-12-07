#pragma once

#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(__GNUC__)
#define DLL_EXPORT __attribute__((dllexport))
#define DLL_IMPORT __attribute__((dllimport))
#else
#define DLL_EXPORT __declspec(dllexport)
#define DLL_IMPORT __declspec(dllimport)
#endif
#else
#if defined(__GNUC__) || defined(__clang__)
#define DLL_EXPORT __attribute__((visibility("default")))
#define DLL_IMPORT
#else
#define DLL_EXPORT
#define DLL_IMPORT
#endif
#endif

#if defined(FYUU_STATIC) || defined(BUILD_STATIC_LIBS)
#define LIB_API
#elif defined(FYUU_ENGINE_EXPORTS)
#define LIB_API DLL_EXPORT
#else
#define LIB_API DLL_IMPORT
#endif

#if defined(_WIN32) && !defined(__GNUC__)
#define LIB_CALL __cdecl
#else
#define LIB_CALL
#endif

#if defined(__cplusplus)
#define NOEXCEPT noexcept(true)
#else
#define NOEXCEPT
#endif
