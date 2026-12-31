function(collect_cxx_modules base_dir group_name out_public_var out_internal_var out_implementation_var)
	file(GLOB_RECURSE public_modules CONFIGURE_DEPENDS
		"${base_dir}/*.ixx"
		"${base_dir}/*.cppm"
		"${base_dir}/*.mpp"
		"${base_dir}/*.cxxm"
		"${base_dir}/*.mxx"
	)
	file(GLOB_RECURSE module_sources CONFIGURE_DEPENDS
		"${base_dir}/internal/*.cpp"
		"${base_dir}/validation/*.cpp"
		"${base_dir}/impl/*.cpp"
	)
	foreach(module_file IN LISTS module_sources)
		file(STRINGS "${module_file}" partition_declaration
			REGEX "^[ \t]*module[ \t]+[^:;]+:[^;]+[ \t]*;"
			LIMIT_COUNT 1
		)
		if(partition_declaration)
			list(APPEND internal_modules "${module_file}")
		else()
			list(APPEND implementation_units "${module_file}")
			if(CMAKE_GENERATOR MATCHES "Visual Studio")
				# Keep MSBuild's dependency scans distinct for identically named backend sources.
				file(RELATIVE_PATH unit_path "${base_dir}" "${module_file}")
				string(REPLACE "/" "_" unit_name "${unit_path}")
				set_property(SOURCE "${module_file}" APPEND PROPERTY VS_SETTINGS
					"ModuleDependenciesFile=$(IntDir)${unit_name}.module.json")
			endif()
		endif()
	endforeach()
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
