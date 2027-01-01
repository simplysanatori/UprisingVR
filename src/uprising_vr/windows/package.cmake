# Windows: the program as a player gets it, in <build>/uprising-windows/bundle: the exe, the DLLs
# it loads, Qt's plugins and the Visual C++ runtime. `ninja uprising_vr_windows_bundle`; what else
# goes into the zip is steam-frame/uprising/package-windows.sh's.

set(UPRISING_VR_VERSION "0.1.0" CACHE STRING "Uprising VR's version (x.y.z, or x.y.z-more)")
if (NOT UPRISING_VR_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)")
    message(FATAL_ERROR "UPRISING_VR_VERSION is not x.y.z: ${UPRISING_VR_VERSION}")
endif()
set(UPRISING_VR_NUMBERS "${CMAKE_MATCH_1},${CMAKE_MATCH_2},${CMAKE_MATCH_3}")
set(UPRISING_VR_SOURCE ${CMAKE_CURRENT_SOURCE_DIR})
configure_file(windows/uprising-vr.rc.in ${CMAKE_CURRENT_BINARY_DIR}/uprising-vr.rc @ONLY)

set_target_properties(uprising_vr PROPERTIES WIN32_EXECUTABLE TRUE)
target_sources(uprising_vr PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/uprising-vr.rc)
# The manifest goes into the program with the linker's own; MinGW's linker takes none, and its
# builds are only a check that the code compiles.
if (MSVC)
    target_sources(uprising_vr PRIVATE windows/uprising-vr.manifest)
    if (TARGET uprising_vr_tests)
        target_sources(uprising_vr_tests PRIVATE windows/uprising-vr.manifest)
    endif()

    # As citra_meta: Qt and the libraries beside the program in bin/, so it and the tests run there.
    include(BundleTarget)
    qt_bundle_target_in_place(uprising_vr)

    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)

    set(library_paths)
    foreach (prefix IN LISTS CMAKE_FIND_ROOT_PATH CMAKE_PREFIX_PATH CMAKE_SYSTEM_PREFIX_PATH)
        list(APPEND library_paths "${prefix}/bin" "${prefix}/lib")
    endforeach()
    list(APPEND library_paths ${CMAKE_SYSTEM_LIBRARY_PATH})

    set(out ${CMAKE_BINARY_DIR}/uprising-windows)
    add_custom_target(uprising_vr_windows_bundle
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${out}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${out}/bundle
        COMMAND ${CMAKE_COMMAND}
            "-DQT_HOST_PATH=\"${QT_HOST_PATH}\""
            "-DQT_TARGET_PATH=\"${QT_TARGET_PATH}\""
            "-DBUNDLE_TARGET_EXECUTE=1"
            "-DBINARY_PATH=${out}"
            "-DEXECUTABLE_PATH=$<TARGET_FILE:uprising_vr>"
            "-DBUNDLE_LIBRARY_PATHS=\"${library_paths}\""
            "-DBUNDLE_QT=ON"
            "-DIN_PLACE=OFF"
            -P "${PROJECT_SOURCE_DIR}/CMakeModules/BundleTarget.cmake"
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}) # not VERBATIM: the quotes above are BundleTarget's
    add_custom_command(TARGET uprising_vr_windows_bundle POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} ${out}/bundle
        VERBATIM) # "Program Files"
    add_dependencies(uprising_vr_windows_bundle uprising_vr)
endif()
