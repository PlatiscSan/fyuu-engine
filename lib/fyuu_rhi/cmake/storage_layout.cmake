if(CMAKE_CURRENT_LIST_FILE STREQUAL CMAKE_SCRIPT_MODE_FILE)
	cmake_policy(SET CMP0057 NEW)
	set(handles instance physical_device logical_device pipeline resource_group_builder resource_group resource view sampler command_execution_bindings command_scheduler)
	file(STRINGS "${PROBE}" objects)
	foreach(object IN LISTS objects)
		file(STRINGS "${object}" records REGEX "FYUU_RHI_LAYOUT:")
		string(REGEX MATCHALL "FYUU_RHI_LAYOUT:[a-z_]+:[1-9][0-9]*:[1-9][0-9]*!" layouts "${records}")
		foreach(layout IN LISTS layouts)
			string(REGEX MATCH "^FYUU_RHI_LAYOUT:([a-z_]+):([0-9]+):([0-9]+)!$" match "${layout}")
			set(handle "${CMAKE_MATCH_1}")
			if(NOT handle IN_LIST handles OR DEFINED size_${handle})
				message(FATAL_ERROR "Unexpected or duplicate FyuuRHI layout in ${object}: ${layout}")
			endif()
			set(size_${handle} "${CMAKE_MATCH_2}")
			set(alignment_${handle} "${CMAKE_MATCH_3}")
		endforeach()
	endforeach()

	set(constants "")
	foreach(handle IN LISTS handles)
		if(NOT DEFINED size_${handle})
			message(FATAL_ERROR "Missing FyuuRHI storage layout for ${handle}")
		endif()
		string(APPEND constants
			"\tinline constexpr auto s_${handle}_storage_size = ${size_${handle}}u;\n"
			"\tinline constexpr auto s_${handle}_storage_alignment = ${alignment_${handle}}u;\n"
		)
	endforeach()
	file(CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
export module fyuu_rhi:storage_layout;

namespace fyuu_rhi::details {
@constants@} // namespace fyuu_rhi::details
]=] @ONLY)
	return()
endif()

function(fyuu_rhi_modules target)
	# The probe uses the same implementation types without the size-dependent handles.
	set(probe "${target}StorageProbe")
	add_library(${probe} OBJECT)
	foreach(property IN ITEMS COMPILE_DEFINITIONS COMPILE_OPTIONS INCLUDE_DIRECTORIES LINK_LIBRARIES)
		get_property(settings TARGET ${target} PROPERTY ${property})
		set_property(TARGET ${probe} PROPERTY ${property} "${settings}")
	endforeach()
	set_property(TARGET ${probe} PROPERTY INTERPROCEDURAL_OPTIMIZATION OFF)
	set_property(TARGET ${probe} PROPERTY VS_GLOBAL_AllProjectBMIsArePublic false)
	target_compile_definitions(${probe} PRIVATE FYUU_RHI_MEASURE_STORAGE)

	set(probe_interfaces ${interface_modules})
	list(FILTER probe_interfaces INCLUDE REGEX "/(fyuu_rhi|core|instance|resource|pipeline|execution)\\.cppm$")
	set(probe_partitions ${internal_modules})
	list(FILTER probe_partitions INCLUDE REGEX "/internal/(backend|dispatching|cache|slang)/|/validation/")
	set(measurement "${PROJECT_SOURCE_DIR}/module/internal/measure_storage.cpp")
	list(REMOVE_ITEM internal_modules "${measurement}")
	set(probe_units ${module_implementation_units})
	list(FILTER probe_units INCLUDE REGEX "/module/impl/frontend[.]cpp$")
	target_sources(${probe} PRIVATE ${probe_units} PRIVATE FILE_SET CXX_MODULES FILES
		${probe_interfaces} ${probe_partitions} "${measurement}"
	)

	set(layout "${CMAKE_CURRENT_BINARY_DIR}/layout/$<CONFIG>/storage_layout.cppm")
	set(generator "${CMAKE_CURRENT_FUNCTION_LIST_FILE}")
	set(record "${CMAKE_CURRENT_BINARY_DIR}/layout/$<CONFIG>/probe-objects.txt")
	file(GENERATE OUTPUT "${record}" CONTENT "$<JOIN:$<TARGET_OBJECTS:${probe}>,\n>")
	add_custom_command(
		OUTPUT "${layout}"
		COMMAND "${CMAKE_COMMAND}" "-DPROBE=${record}" "-DOUTPUT=${layout}" -P "${generator}"
		DEPENDS ${probe} $<TARGET_OBJECTS:${probe}> "${record}" "${generator}"
		COMMENT "Generating FyuuRHI inline storage sizes and alignments"
		VERBATIM
	)
	target_sources(${target}
		PUBLIC FILE_SET CXX_MODULES FILES ${interface_modules}
		PUBLIC FILE_SET internal_modules TYPE CXX_MODULES FILES ${internal_modules}
		PUBLIC FILE_SET storage_layout TYPE CXX_MODULES
			BASE_DIRS "${CMAKE_CURRENT_BINARY_DIR}/layout"
			FILES "${layout}"
	)
endfunction()
