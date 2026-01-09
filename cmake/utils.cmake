function(target_treat_all_warnings_as_errors Target)
	# Treat warnings as errors
	set_target_properties(${Target} PROPERTIES COMPILE_WARNING_AS_ERROR ON)

	# Turn all warnings on
	if (MSVC)
		target_compile_options(${Target} PRIVATE /W4)
		# Disable warnings from external Skia headers
		# C4244/C4267: int/float conversions
		# C4201: nameless struct/union (used in skcms)
		target_compile_options(${Target} PRIVATE /wd4244 /wd4267 /wd4201)
	elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang")
		# Clang: use pedantic but allow anonymous structs (common in graphics code)
		target_compile_options(${Target} PRIVATE -Wall -Wextra -Wpedantic -Wno-gnu-anonymous-struct -Wno-nested-anon-types)
	else()
		# GCC: skip -pedantic as it prohibits anonymous structs with no granular disable
		target_compile_options(${Target} PRIVATE -Wall -Wextra)
	endif()
endfunction()
