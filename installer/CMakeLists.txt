# VI-Setup.exe and VI-Uninstall.exe (installer/setup.cpp).
# Configure with -DVI_PAYLOAD=<folder laid out as installed> (VI Launcher.exe, VI-MP.exe,
# Content\App\... with README.txt there, nothing else at the root). Build vi_uninstall first, then vi_setup:
# the uninstaller is built into the setup (RCDATA 99), the payload as RCDATA 1000+.
cmake_minimum_required(VERSION 3.21)
project(VISetup LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Hardening (security review, finding 24): Control Flow Guard.
if(MSVC)
    add_compile_options(/guard:cf)
    add_link_options(/guard:cf)
endif()

file(TO_CMAKE_PATH "${VI_PAYLOAD}" VI_PAYLOAD)   # forward slashes: a backslash path breaks the .rc strings
if(NOT VI_PAYLOAD OR NOT EXISTS "${VI_PAYLOAD}/VI Launcher.exe")
    message(FATAL_ERROR "VI_PAYLOAD must be the release folder (with VI Launcher.exe at its root).")
endif()

set(OUT ${CMAKE_CURRENT_BINARY_DIR}/out)
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/generated)

# Uninstaller: no payload.
# The uninstaller's icon: a trash can (branding/uninstall.ico, when there).
set(VI_UNINSTALL_RC "")
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../branding/uninstall.ico)
    set(VI_UNINSTALL_RC "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/../branding/uninstall.ico\"
")
endif()
file(CONFIGURE OUTPUT ${GEN}/uninstall.rc CONTENT "${VI_UNINSTALL_RC}")
add_executable(vi_uninstall WIN32 setup.cpp ${GEN}/uninstall.rc ../src/common/version.rc ../src/common/app.manifest)
target_compile_definitions(vi_uninstall PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN VI_UNINSTALL)

# Setup: manifest + every payload file + the uninstaller.
file(GLOB_RECURSE VI_FILES LIST_DIRECTORIES false RELATIVE "${VI_PAYLOAD}" "${VI_PAYLOAD}/*")
list(SORT VI_FILES)
set(manifest "")
set(rc "100 RCDATA \"${GEN}/manifest.txt\"\n99 RCDATA \"${OUT}/VI-Uninstall.exe\"\n")
set(id 1000)
foreach(f ${VI_FILES})
    string(REPLACE "/" "\\" win "${f}")
    string(APPEND manifest "${id}|${win}\n")
    string(APPEND rc "${id} RCDATA \"${VI_PAYLOAD}/${f}\"\n")
    math(EXPR id "${id} + 1")
endforeach()
file(CONFIGURE OUTPUT ${GEN}/manifest.txt CONTENT "${manifest}")
file(CONFIGURE OUTPUT ${GEN}/setup.rc CONTENT "${rc}")
add_executable(vi_setup WIN32 setup.cpp ${GEN}/setup.rc ../src/common/version.rc ../src/common/app.manifest)
target_compile_definitions(vi_setup PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN VI_SETUP)
add_dependencies(vi_setup vi_uninstall)

foreach(t vi_setup vi_uninstall)
    target_link_libraries(${t} PRIVATE user32 gdi32 msimg32 ole32 shell32 advapi32 version)
    target_compile_options(${t} PRIVATE /utf-8 /W4 $<$<CONFIG:Release>:/O2>)
    set_target_properties(${t} PROPERTIES RUNTIME_OUTPUT_DIRECTORY_RELEASE ${OUT})
endforeach()
set_target_properties(vi_setup PROPERTIES OUTPUT_NAME "VI-Setup")
set_target_properties(vi_uninstall PROPERTIES OUTPUT_NAME "VI-Uninstall")

# Update installer: VI-Update-<version>.exe, the same payload, replaces our files in an install.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/../src/common/version.h VI_VERSION_LINE REGEX "#define VI_VERSION_STR ")
string(REGEX REPLACE ".*\"(.*)\".*" "\\1" VI_VERSION "${VI_VERSION_LINE}")
add_executable(vi_patch WIN32 setup.cpp ${GEN}/setup.rc ../src/common/version.rc ../src/common/app.manifest)
target_compile_definitions(vi_patch PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN VI_PATCH)
add_dependencies(vi_patch vi_uninstall)
target_link_libraries(vi_patch PRIVATE user32 gdi32 msimg32 ole32 shell32 advapi32 version)
target_compile_options(vi_patch PRIVATE /utf-8 /W4 $<$<CONFIG:Release>:/O2>)
set_target_properties(vi_patch PROPERTIES RUNTIME_OUTPUT_DIRECTORY_RELEASE ${OUT} OUTPUT_NAME "VI-Update-${VI_VERSION}")
