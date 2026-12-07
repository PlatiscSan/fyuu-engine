function(collect_cxx_modules base_dir group_name out_public_var out_internal_var out_implementation_var)
	file(GLOB_RECURSE public_modules CONFIGURE_DEPENDS
		"${base_dir}/*.ixx"
		"${base_dir}/*.cppm"
		"${base_dir}/*.mpp"
		"${base_dir}/*.cxxm"
		"${base_dir}/*.mxx"
	)

	## @brief Classifies internal .cpp sources by their module declarations, not filename suffixes.
	file(GLOB_RECURSE internal_sources CONFIGURE_DEPENDS
		"${base_dir}/internal/*.cpp"
	)
	set(internal_modules)
	set(internal_implementation_units)
	foreach(internal_source IN LISTS internal_sources)
		file(STRINGS "${internal_source}" implementation_declaration
			REGEX "^[ \t]*module[ \t]+[A-Za-z_][A-Za-z_0-9.]*[ \t]*;"
			LIMIT_COUNT 1
		)
		if(implementation_declaration)
			list(APPEND internal_implementation_units "${internal_source}")
		else()
			list(APPEND internal_modules "${internal_source}")
		endif()
	endforeach()
	if(MSVC AND CMAKE_GENERATOR MATCHES "^Visual Studio" AND internal_modules)
		# MSBuild must emit and register IFCs for non-exported .cpp partitions.
		set_source_files_properties(${internal_modules} PROPERTIES
			VS_SETTINGS "CompileAs=CompileAsCppModuleInternalPartition"
		)
	endif()
	file(GLOB_RECURSE implementation_units CONFIGURE_DEPENDS
		"${base_dir}/impl/*.cpp"
	)
	list(APPEND implementation_units ${internal_implementation_units})

	foreach(module_file IN LISTS public_modules internal_modules implementation_units)
		file(RELATIVE_PATH relative_path "${base_dir}" "${module_file}")
		get_filename_component(directory_path "${relative_path}" DIRECTORY)
		if(group_name AND directory_path)
			set(source_group_path "${group_name}\\${directory_path}")
		elseif(group_name)
			set(source_group_path "${group_name}")
		else()
			set(source_group_path "${directory_path}")
		endif()
		if(source_group_path)
			source_group("Module\\${source_group_path}" FILES "${module_file}")
		else()
			source_group("Module" FILES "${module_file}")
		endif()
	endforeach()

	set(${out_public_var} ${public_modules} PARENT_SCOPE)
	set(${out_internal_var} ${internal_modules} PARENT_SCOPE)
	set(${out_implementation_var} ${implementation_units} PARENT_SCOPE)
endfunction()
