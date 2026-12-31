include("${VCPKG_ROOT_DIR}/triplets/community/wasm32-emscripten.cmake")
list(APPEND VCPKG_ENV_PASSTHROUGH_UNTRACKED EMSDK_PYTHON EMSDK_NODE)
set(VCPKG_C_FLAGS "-sWASM_WORKERS=1")
set(VCPKG_CXX_FLAGS "-sWASM_WORKERS=1 -fexceptions")
