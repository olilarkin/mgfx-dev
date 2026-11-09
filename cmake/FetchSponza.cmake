# FetchSponza.cmake
#
# Downloads the Crytek Sponza glTF scene from KhronosGroup/glTF-Sample-Assets
# (pinned commit) for the wgpu_demo "Deferred Rendering" example.
#
# The model files are licensed under the CRYENGINE Limited License Agreement,
# so they are downloaded into the FetchContent cache instead of being committed.
# The download (~53 MB, 71 files) happens once; later configures reuse it.
#
# Usage:
#   include(FetchSponza)
#   mgfx_fetch_sponza(SPONZA_GLTF_PATH)   # empty on failure / unsupported
#
# Disable with -DMGFX_FETCH_SPONZA=OFF.

set(MGFX_SPONZA_COMMIT "4995a638c96dbc94376d3d6164e70fee3ac7f7a2")

function(mgfx_fetch_sponza OUT_VAR)
    set(${OUT_VAR} "" PARENT_SCOPE)

    if(CMAKE_VERSION VERSION_LESS 3.19)
        message(WARNING "FetchSponza: CMake >= 3.19 required (string(JSON)); skipping Sponza download")
        return()
    endif()

    if(FETCHCONTENT_BASE_DIR)
        set(_root "${FETCHCONTENT_BASE_DIR}")
    else()
        set(_root "${CMAKE_BINARY_DIR}/_deps")
    endif()
    string(SUBSTRING "${MGFX_SPONZA_COMMIT}" 0 10 _short)
    set(_dir "${_root}/sponza-${_short}")
    set(_stamp "${_dir}/.download-complete")
    set(_gltf "${_dir}/Sponza.gltf")

    if(EXISTS "${_stamp}")
        set(${OUT_VAR} "${_gltf}" PARENT_SCOPE)
        return()
    endif()

    set(_base_url "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/${MGFX_SPONZA_COMMIT}/Models/Sponza")
    message(STATUS "FetchSponza: downloading Sponza glTF (~53 MB) to ${_dir}")

    # Download a single file relative to the Sponza directory; sets _ok in caller scope
    macro(_sponza_download rel dest)
        file(DOWNLOAD "${_base_url}/${rel}" "${dest}" STATUS _status TLS_VERIFY ON)
        list(GET _status 0 _code)
        if(NOT _code EQUAL 0)
            list(GET _status 1 _msg)
            message(WARNING "FetchSponza: failed to download ${rel}: ${_msg}")
            set(_ok FALSE)
        endif()
    endmacro()

    set(_ok TRUE)
    _sponza_download("glTF/Sponza.gltf" "${_gltf}")
    _sponza_download("LICENSE.md" "${_dir}/LICENSE.md")
    if(NOT _ok)
        return()
    endif()

    # Collect every buffer and image URI referenced by the glTF
    file(READ "${_gltf}" _json)
    set(_uris "")
    foreach(_kind buffers images)
        string(JSON _count ERROR_VARIABLE _err LENGTH "${_json}" ${_kind})
        if(_err OR _count EQUAL 0)
            continue()
        endif()
        math(EXPR _last "${_count} - 1")
        foreach(_i RANGE ${_last})
            string(JSON _uri ERROR_VARIABLE _err GET "${_json}" ${_kind} ${_i} uri)
            if(NOT _err AND _uri AND NOT _uri MATCHES "^data:")
                list(APPEND _uris "${_uri}")
            endif()
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES _uris)

    foreach(_uri IN LISTS _uris)
        if(NOT EXISTS "${_dir}/${_uri}")
            _sponza_download("glTF/${_uri}" "${_dir}/${_uri}")
        endif()
    endforeach()

    if(NOT _ok)
        message(WARNING "FetchSponza: incomplete download; Deferred Rendering will fall back to DamagedHelmet")
        return()
    endif()

    file(WRITE "${_stamp}" "${MGFX_SPONZA_COMMIT}\n")
    set(${OUT_VAR} "${_gltf}" PARENT_SCOPE)
endfunction()
