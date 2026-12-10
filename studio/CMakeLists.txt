set(FYUU_STUDIO_PROJECT "${CMAKE_CURRENT_SOURCE_DIR}/FyuuStudio.csproj")
find_program(FYUU_DOTNET_EXECUTABLE dotnet REQUIRED)

if(CMAKE_GENERATOR MATCHES "^Visual Studio")
	include_external_msproject(
		FyuuStudio
		"${FYUU_STUDIO_PROJECT}"
		TYPE "9A19103F-16F7-4668-BE54-9A1E7A4F7556"
		PLATFORM "Any CPU"
		FyuuEngine
	)
else()
	file(GLOB FYUU_STUDIO_SOURCES CONFIGURE_DEPENDS
		"${CMAKE_CURRENT_SOURCE_DIR}/Interop/*.cs"
		"${CMAKE_CURRENT_SOURCE_DIR}/Documents/*.cs"
		"${CMAKE_CURRENT_SOURCE_DIR}/Runtime/*.cs"
		"${CMAKE_CURRENT_SOURCE_DIR}/Startup/*.cs"
		"${CMAKE_CURRENT_SOURCE_DIR}/Themes/*.axaml"
		"${CMAKE_CURRENT_SOURCE_DIR}/Themes/*.cs"
		"${CMAKE_CURRENT_SOURCE_DIR}/ViewModels/*.cs"
		"${CMAKE_CURRENT_SOURCE_DIR}/Views/*.axaml"
		"${CMAKE_CURRENT_SOURCE_DIR}/Views/*.cs"
	)
	add_custom_target(FyuuStudio ALL
		COMMAND "${FYUU_DOTNET_EXECUTABLE}" build "${FYUU_STUDIO_PROJECT}"
			--configuration "$<CONFIG>"
			--artifacts-path "${CMAKE_CURRENT_BINARY_DIR}/artifacts"
			"-p:FyuuNativeOutputDir=$<TARGET_FILE_DIR:FyuuEngine>"
		DEPENDS FyuuEngine
		SOURCES "${FYUU_STUDIO_PROJECT}" Program.cs App.axaml App.axaml.cs ${FYUU_STUDIO_SOURCES}
		VERBATIM
	)
endif()

add_custom_target(FyuuStudioGenerateBindings
	COMMAND "${FYUU_DOTNET_EXECUTABLE}" tool restore
	COMMAND "${FYUU_DOTNET_EXECUTABLE}" tool run ClangSharpPInvokeGenerator
		"@studio/generate-bindings.rsp"
		--output "${CMAKE_CURRENT_BINARY_DIR}/FyuuNative.g.cs"
	COMMAND "${CMAKE_COMMAND}" -E copy_if_different
		"${CMAKE_CURRENT_BINARY_DIR}/FyuuNative.g.cs"
		"${CMAKE_CURRENT_SOURCE_DIR}/Interop/FyuuNative.g.cs"
	WORKING_DIRECTORY "${PROJECT_ROOT_DIR}"
	VERBATIM
)
