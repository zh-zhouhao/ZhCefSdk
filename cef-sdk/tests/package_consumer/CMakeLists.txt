cmake_minimum_required(VERSION 3.25)
project(cef_sdk_package_consumer LANGUAGES CXX)

find_package(cef_sdk CONFIG REQUIRED)

add_executable(cef_sdk_package_consumer
    main.cpp
    legacy_api_compile.cpp)
target_link_libraries(cef_sdk_package_consumer PRIVATE cef_sdk::cef_sdk)
cef_sdk_deploy_runtime(cef_sdk_package_consumer)
