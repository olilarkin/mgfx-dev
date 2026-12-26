# Stages the demo project for tools/wasm/index.html: copies the js_canvas_demo scripts
# and their assets, or tools/wasm/starter in a source tree without examples, into <OUTPUT_DIR>/project and writes project/manifest.json,
# which lists every file (the page copies them into the runtime's filesystem)
# and the scripts to offer.
#
#   cmake -DSOURCE_DIR=<repo> -DOUTPUT_DIR=<dir> [-DHAS_CAMERA=ON] -P stage_project.cmake

set(PROJECT_DIR "${OUTPUT_DIR}/project")
file(REMOVE_RECURSE "${PROJECT_DIR}")
if(EXISTS "${SOURCE_DIR}/examples/js_canvas/scripts")
  file(COPY "${SOURCE_DIR}/examples/js_canvas/scripts" DESTINATION "${PROJECT_DIR}")
  file(COPY "${SOURCE_DIR}/examples/js_canvas/fonts" DESTINATION "${PROJECT_DIR}")
  file(COPY "${SOURCE_DIR}/examples/webgpu_js_demo/" DESTINATION "${PROJECT_DIR}/scripts/webgpu")
  # Bundled by "make web-sketches"
  foreach(sketches IN ITEMS examples p5 typescript typegpu three)
    if(EXISTS "${SOURCE_DIR}/build/web-sketches/${sketches}")
      file(COPY "${SOURCE_DIR}/build/web-sketches/${sketches}" DESTINATION "${PROJECT_DIR}/scripts")
    endif()
  endforeach()
  set(DEFAULT_SCRIPT "scripts/audiopluginui.js")
else()
  file(COPY "${SOURCE_DIR}/tools/wasm/starter/" DESTINATION "${PROJECT_DIR}")
  set(DEFAULT_SCRIPT "scripts/main.js")
endif()

file(GLOB_RECURSE FILES RELATIVE "${PROJECT_DIR}" "${PROJECT_DIR}/*")
list(FILTER FILES EXCLUDE REGEX "(^|/)\\.[^/]*$")   # .DS_Store and friends
list(FILTER FILES EXCLUDE REGEX "\\.md$")
list(SORT FILES)

# Entry scripts: the top level of scripts/ and of the folders added above, minus helpers
# and demos of features a page does not have (native webviews, extra windows),
# or that this build does not have (the camera).
set(SCRIPTS ${FILES})
list(FILTER SCRIPTS INCLUDE REGEX "^scripts/((examples|p5|webgpu|typescript|typegpu|three)/)?[^/]+\\.js$|^scripts/litegraph/demo\\.js$")
list(FILTER SCRIPTS EXCLUDE REGEX "^scripts/(utils|webview_demo|multiwindow_demo)\\.js$")
if(NOT HAS_CAMERA)
  list(FILTER SCRIPTS EXCLUDE REGEX "^scripts/camera_effects\\.js$")
endif()

function(json_array out)
  set(json "")
  foreach(item ${ARGN})
    string(APPEND json "    \"${item}\",\n")
  endforeach()
  string(REGEX REPLACE ",\n$" "\n" json "${json}")
  set(${out} "${json}" PARENT_SCOPE)
endfunction()

json_array(FILES_JSON ${FILES})
json_array(SCRIPTS_JSON ${SCRIPTS})
file(WRITE "${PROJECT_DIR}/manifest.json"
"{
  \"default\": \"${DEFAULT_SCRIPT}\",
  \"scripts\": [
${SCRIPTS_JSON}  ],
  \"files\": [
${FILES_JSON}  ]
}
")
