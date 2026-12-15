cmake_minimum_required(VERSION 3.25)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

project(cef_sdk_demos VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "demo requires Windows with MSVC.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "demo requires an x64 generator. Configure with -A x64.")
endif()

find_package(cef_sdk CONFIG REQUIRED)

# 所有子工程共用编译、部署和安装规则；子工程自己负责声明 project 和 target。
function(configure_cef_sdk_demo target config_file)
    if(NOT TARGET ${target})
        message(FATAL_ERROR "Unknown demo target: ${target}")
    endif()
    if(NOT EXISTS "${config_file}")
        message(FATAL_ERROR "Missing JSAPI configuration: ${config_file}")
    endif()

    # 每个示例使用独立运行目录，防止 EXE、jsapi.config.json 和 CEF 缓存互相干扰。
    set(target_output_dir "${CMAKE_BINARY_DIR}/bin/$<CONFIG>/${target}")

    target_compile_features(${target} PRIVATE cxx_std_17)
    target_compile_definitions(${target} PRIVATE
        UNICODE
        _UNICODE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
    target_compile_options(${target} PRIVATE
        /utf-8
        /permissive-
        /Zc:__cplusplus
        /W4
        $<$<CONFIG:Release>:/Zi>
    )
    target_link_options(${target} PRIVATE
        $<$<CONFIG:Release>:/DEBUG:FULL>
        $<$<CONFIG:Release>:/OPT:REF>
        $<$<CONFIG:Release>:/OPT:ICF>
    )
    target_link_libraries(${target} PRIVATE
        cef_sdk::cef_sdk
        user32
    )

    set_property(TARGET ${target} PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${target_output_dir}"
        PDB_OUTPUT_DIRECTORY "${target_output_dir}"
        COMPILE_PDB_OUTPUT_DIRECTORY
            "${CMAKE_BINARY_DIR}/obj/$<CONFIG>/${target}"
    )

    cef_sdk_deploy_runtime(${target})

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${config_file}"
            "$<TARGET_FILE_DIR:${target}>/jsapi.config.json"
        COMMENT "Deploying JSAPI configuration for ${target}"
        VERBATIM
    )

    # 每个工程都是独立可运行包，拥有自己的 EXE、配置和 CEF 运行时。
    set(debug_install_dir "${target}/debug/${CMAKE_INSTALL_BINDIR}")
    set(release_install_dir "${target}/${CMAKE_INSTALL_BINDIR}")

    install(TARGETS ${target}
        RUNTIME DESTINATION
            "$<IF:$<CONFIG:Debug>,${debug_install_dir},${release_install_dir}>"
    )
    install(FILES "$<TARGET_PDB_FILE:${target}>"
        DESTINATION
            "$<IF:$<CONFIG:Debug>,${debug_install_dir},${release_install_dir}>"
        OPTIONAL)

    install(FILES "${config_file}"
        DESTINATION "${debug_install_dir}"
        CONFIGURATIONS Debug)
    install(FILES "${config_file}"
        DESTINATION "${release_install_dir}"
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

    install(DIRECTORY "${cef_sdk_RUNTIME_DEBUG_DIR}/"
        DESTINATION "${debug_install_dir}"
        CONFIGURATIONS Debug)
    install(DIRECTORY "${cef_sdk_RUNTIME_RELEASE_DIR}/"
        DESTINATION "${release_install_dir}"
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
endfunction()

add_subdirectory(001_jsapi_demo)
add_subdirectory(002_bidirectional_demo)
