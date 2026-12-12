# Backport quickjs-ng/quickjs@397310610529adee8b6d763f7cbe3cb3d2fbaa09
# until jsengine updates its pin. Stack-backed argument references are not
# GC objects. Marking them can corrupt the collector's object list.
function(mgfx_fix_quickjs_arguments)
  get_target_property(dir qjs SOURCE_DIR)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dir}/quickjs.c")
  file(READ "${dir}/quickjs.c" source)
  set(before "if (var_refs[i])\n                    mark_func(rt, &var_refs[i]->header);")
  set(after "if (var_refs[i] && var_refs[i]->is_detached)\n                    mark_func(rt, &var_refs[i]->header);")
  string(FIND "${source}" "${before}" offset)
  if(offset GREATER_EQUAL 0)
    string(REPLACE "${before}" "${after}" source "${source}")
    # Keep both submodule checkouts untouched.
    set(patched "${CMAKE_CURRENT_BINARY_DIR}/mgfx_quickjs.c")
    file(CONFIGURE OUTPUT "${patched}" CONTENT "@source@" @ONLY)
    get_target_property(sources qjs SOURCES)
    list(TRANSFORM sources REPLACE "^quickjs[.]c$" "${patched}")
    set_property(TARGET qjs PROPERTY SOURCES "${sources}")
  endif()
endfunction()

mgfx_fix_quickjs_arguments()
