cmake_minimum_required(VERSION 3.25)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

project(cef_sdk VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "This CEF distribution and cef_sdk currently require Windows with MSVC.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "cef_sdk requires an x64 generator. Configure with -A x64.")
endif()

set(CEF_ROOT "" CACHE PATH
    "CEF binary distribution root (contains CMakeLists.txt, include, Debug, Release and Resources)")

if(NOT EXISTS "${CEF_ROOT}/CMakeLists.txt"
   OR NOT EXISTS "${CEF_ROOT}/include/cef_app.h"
   OR NOT EXISTS "${CEF_ROOT}/Resources/icudtl.dat")
    message(FATAL_ERROR
        "CEF_ROOT is invalid: '${CEF_ROOT}'. "
        "Use the sibling CEF distribution via CMakePresets.json or pass -DCEF_ROOT=<path>.")
endif()

# The official CEF wrapper defaults to /MT. The SDK ABI and packaged binaries
# use the DLL CRT: /MDd for Debug and /MD for non-Debug configurations.
set(CEF_RUNTIME_LIBRARY_FLAG "/MD" CACHE STRING "CEF runtime library flag" FORCE)

list(PREPEND CMAKE_MODULE_PATH "${CEF_ROOT}/cmake")
find_package(CEF REQUIRED)

add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}"
                 "${CMAKE_CURRENT_BINARY_DIR}/libcef_dll_wrapper")
ADD_LOGICAL_TARGET("libcef_lib" "${CEF_LIB_DEBUG}" "${CEF_LIB_RELEASE}")

add_library(cef_sdk SHARED)
add_library(cef_sdk::cef_sdk ALIAS cef_sdk)

target_sources(cef_sdk
    PRIVATE
        src/cef_sdk.cpp
        src/global.h
        src/sdk_client.h
        src/sdk_ipc.cpp
        src/sdk_ipc.h
        src/sdkapp.cpp
        src/sdkapp.h
        src/v8_handler.h
        src/util/util.cpp
        src/util/util.h
        third_party/nlohmann/json.hpp
    PUBLIC
        FILE_SET public_headers
        TYPE HEADERS
        BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/include"
        FILES
            include/cef_sdk.h
            include/cef_sdk/cef_sdk.h
            include/cef_sdk/export.h
            include/cef_sdk/jsapi.h
)

SET_LIBRARY_TARGET_PROPERTIES(cef_sdk)

target_compile_features(cef_sdk PUBLIC cxx_std_17)
target_compile_definitions(cef_sdk
    PRIVATE
        CE_SDK_BUILD
        UNICODE
        _UNICODE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
)
target_compile_options(cef_sdk
    PRIVATE
        /utf-8
        /permissive-
        /Zc:__cplusplus
        /W4
        $<$<CONFIG:Release>:/Zi>
)
target_link_options(cef_sdk
    PRIVATE
        $<$<CONFIG:Release>:/DEBUG:FULL>
        $<$<CONFIG:Release>:/OPT:REF>
        $<$<CONFIG:Release>:/OPT:ICF>
)

set_property(TARGET cef_sdk PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

target_include_directories(cef_sdk
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CEF_ROOT}"
)

target_link_libraries(cef_sdk
    PRIVATE
        libcef_dll_wrapper
        libcef_lib
        delayimp
        ${CEF_STANDARD_LIBS}
)

set_target_properties(cef_sdk PROPERTIES
    OUTPUT_NAME cef_sdk
    DEBUG_POSTFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/$<CONFIG>"
    PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
    COMPILE_PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/obj/$<CONFIG>"
)

# vcpkg-style layout in one prefix:
#   Release -> bin, lib
#   Debug   -> debug/bin, debug/lib
install(TARGETS cef_sdk
    EXPORT cef_sdkTargets
    RUNTIME DESTINATION "$<IF:$<CONFIG:Debug>,debug/${CMAKE_INSTALL_BINDIR},${CMAKE_INSTALL_BINDIR}>"
    ARCHIVE DESTINATION "$<IF:$<CONFIG:Debug>,debug/${CMAKE_INSTALL_LIBDIR},${CMAKE_INSTALL_LIBDIR}>"
    LIBRARY DESTINATION "$<IF:$<CONFIG:Debug>,debug/${CMAKE_INSTALL_LIBDIR},${CMAKE_INSTALL_LIBDIR}>"
    FILE_SET public_headers DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)

if(MSVC)
    install(FILES "$<TARGET_PDB_FILE:cef_sdk>"
        DESTINATION "$<IF:$<CONFIG:Debug>,debug/${CMAKE_INSTALL_BINDIR},${CMAKE_INSTALL_BINDIR}>"
        OPTIONAL)
endif()

set(CEF_RUNTIME_FILES
    chrome_elf.dll
    d3dcompiler_47.dll
    libcef.dll
    libEGL.dll
    libGLESv2.dll
    snapshot_blob.bin
    v8_context_snapshot.bin
    vk_swiftshader.dll
    vk_swiftshader_icd.json
    vulkan-1.dll
)
set(CEF_RESOURCE_FILES
    chrome_100_percent.pak
    chrome_200_percent.pak
    icudtl.dat
    resources.pak
)

foreach(file_name IN LISTS CEF_RUNTIME_FILES)
    install(FILES "${CEF_ROOT}/Debug/${file_name}"
        DESTINATION "debug/${CMAKE_INSTALL_BINDIR}"
        CONFIGURATIONS Debug)
    install(FILES "${CEF_ROOT}/Release/${file_name}"
        DESTINATION "${CMAKE_INSTALL_BINDIR}"
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
endforeach()

foreach(file_name IN LISTS CEF_RESOURCE_FILES)
    install(FILES "${CEF_ROOT}/Resources/${file_name}"
        DESTINATION "debug/${CMAKE_INSTALL_BINDIR}"
        CONFIGURATIONS Debug)
    install(FILES "${CEF_ROOT}/Resources/${file_name}"
        DESTINATION "${CMAKE_INSTALL_BINDIR}"
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
endforeach()

install(DIRECTORY "${CEF_ROOT}/Resources/locales"
    DESTINATION "debug/${CMAKE_INSTALL_BINDIR}"
    CONFIGURATIONS Debug)
install(DIRECTORY "${CEF_ROOT}/Resources/locales"
    DESTINATION "${CMAKE_INSTALL_BINDIR}"
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

set(CEF_SDK_INSTALL_CMAKEDIR "${CMAKE_INSTALL_DATADIR}/cef_sdk")

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cef_sdkConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cef_sdkConfig.cmake"
    INSTALL_DESTINATION "${CEF_SDK_INSTALL_CMAKEDIR}"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/cef_sdkConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion
)

install(EXPORT cef_sdkTargets
    FILE cef_sdkTargets.cmake
    NAMESPACE cef_sdk::
    DESTINATION "${CEF_SDK_INSTALL_CMAKEDIR}"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/cef_sdkConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/cef_sdkConfigVersion.cmake"
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/usage"
    DESTINATION "${CEF_SDK_INSTALL_CMAKEDIR}"
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
    DESTINATION "${CEF_SDK_INSTALL_CMAKEDIR}")
install(FILES "${CEF_ROOT}/LICENSE.txt"
    DESTINATION "${CEF_SDK_INSTALL_CMAKEDIR}"
    RENAME CEF-LICENSE.txt)
