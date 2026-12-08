include(CheckCXXSourceCompiles)
include(CMakePushCheckState)

function(embed_example_shaders target)
    set(shader_dir "${CMAKE_CURRENT_SOURCE_DIR}/shader")
    list(GET ARGN 0 probe_shader)
    cmake_push_check_state(RESET)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        set(CMAKE_REQUIRED_FLAGS "/Zc:preprocessor")
    endif()
    check_cxx_source_compiles("
constexpr unsigned char shader[]{
#embed \"${shader_dir}/${probe_shader}\"
};
static_assert(sizeof(shader) > 0);
" FYUU_EXAMPLE_HAS_EMBED)
    cmake_pop_check_state()

    set(embedded_dir "${CMAKE_CURRENT_BINARY_DIR}/shader")
    if(FYUU_EXAMPLE_HAS_EMBED)
        target_compile_definitions(${target} PRIVATE FYUU_EXAMPLE_HAS_EMBED)
    else()
        target_include_directories(${target} PRIVATE "${embedded_dir}")
    endif()

    foreach(shader IN LISTS ARGN)
        set(shader_file "${shader_dir}/${shader}")
        set_source_files_properties("${shader_file}" PROPERTIES HEADER_FILE_ONLY TRUE)
        target_sources(${target} PRIVATE "${shader_file}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader_file}")
        if(NOT FYUU_EXAMPLE_HAS_EMBED)
            file(READ "${shader_file}" source_hex HEX)
            string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," source_bytes "${source_hex}")
            file(CONFIGURE OUTPUT "${embedded_dir}/${shader}.bytes" CONTENT "${source_bytes}\n")
        endif()
    endforeach()
endfunction()
