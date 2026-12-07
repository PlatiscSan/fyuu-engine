cmake_minimum_required(VERSION 4.2.3)

project(FyuuStudio LANGUAGES NONE)

if(CMAKE_GENERATOR MATCHES "Visual Studio")
	set(FYUU_STUDIO_RUNTIME_DIRECTORY
		"${PROJECT_ROOT_DIR}/cmake-build/dotnet/bin/$<CONFIG>/FyuuStudio"
	)
	add_custom_target(FyuuStudioNativeDeploy
		COMMAND ${CMAKE_COMMAND}
			-DFYUU_RUNTIME_LIBRARY=$<TARGET_FILE:FyuuEngine>
			-DFYUU_RUNTIME_DESTINATION=${FYUU_STUDIO_RUNTIME_DIRECTORY}
			-DFYUU_RUNTIME_SEARCH_DIRECTORY=$<IF:$<CONFIG:Debug>,${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/bin,${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin>
			-P "${PROJECT_ROOT_DIR}/cmake/deploy_runtime_dependencies.cmake"
		DEPENDS FyuuEngine
		VERBATIM
	)
	if(WIN32 AND DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
		set(FYUU_STUDIO_DXC_DIRECTORY
			"${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin"
		)
		foreach(FYUU_STUDIO_DXC_RUNTIME IN ITEMS dxcompiler.dll dxil.dll)
			if(EXISTS "${FYUU_STUDIO_DXC_DIRECTORY}/${FYUU_STUDIO_DXC_RUNTIME}")
				add_custom_command(TARGET FyuuStudioNativeDeploy POST_BUILD
					COMMAND ${CMAKE_COMMAND} -E copy_if_different
						"${FYUU_STUDIO_DXC_DIRECTORY}/${FYUU_STUDIO_DXC_RUNTIME}"
						"${FYUU_STUDIO_RUNTIME_DIRECTORY}"
					VERBATIM
				)
			endif()
		endforeach()
	endif()
	include_external_msproject(
		FyuuStudio
		"${CMAKE_CURRENT_SOURCE_DIR}/FyuuStudio.csproj"
		TYPE FAE04EC0-301F-11D3-BF4B-00C04F79EFBC
		PLATFORM AnyCPU
		FyuuEngine
	)
	# Deploy the native Runtime used by optional preview.
	add_dependencies(FyuuStudio FyuuStudioNativeDeploy)
else()
	find_program(DOTNET_EXECUTABLE dotnet REQUIRED)
	add_custom_target(FyuuStudio
		COMMAND ${DOTNET_EXECUTABLE} build
			"${CMAKE_CURRENT_SOURCE_DIR}/FyuuStudio.csproj"
			--configuration Release
			--property:FyuuNativeOutputDir=$<TARGET_FILE_DIR:FyuuEngine>
			--property:OutputPath=${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/FyuuStudio/
			--property:BaseIntermediateOutputPath=${CMAKE_BINARY_DIR}/obj/FyuuStudio/
			--property:MSBuildProjectExtensionsPath=${CMAKE_BINARY_DIR}/obj/FyuuStudio/
		DEPENDS FyuuEngine
		USES_TERMINAL
	)
endif()
