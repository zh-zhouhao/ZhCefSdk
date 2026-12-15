# 这个子目录生成一个独立的 Windows GUI 可执行文件。
# 目录名、CMake project 名称和最终 EXE 名称保持一致，便于单独构建和部署。
project(001_jsapi_demo VERSION 1.0.0 LANGUAGES CXX)

# 前端资源作为工程文件列出，方便在 IDE 中查看和维护。
# 它们不会被编译成 C++，构建后会复制到 EXE 旁边的 resources/web 目录。
set(web_resources
    resources/web/index.html
    resources/web/css/app.css
    resources/web/js/app.js
)

# WIN32 表示使用 WinMain 作为入口，不弹出控制台窗口。
add_executable(${PROJECT_NAME} WIN32
    src/main.cpp
    config/jsapi.config.json
    ${web_resources}
)

# 在 Visual Studio 的项目树中按 resources 目录展示 HTML、CSS 和 JS 文件。
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    PREFIX "resources"
    FILES ${web_resources})
# 告诉 CMake 这些资源只作为工程文件展示，不参与 C++ 编译。
set_source_files_properties(${web_resources} PROPERTIES HEADER_FILE_ONLY TRUE)

# 顶层 demo/CMakeLists.txt 在这个函数中统一完成以下工作：
# 链接 cef_sdk、设置 C++17 和 MSVC 编译选项、部署 CEF 运行时、复制 JSAPI 配置，
# 以及为 Debug/Release 生成独立的安装目录。
configure_cef_sdk_demo(
    ${PROJECT_NAME}
    "${CMAKE_CURRENT_SOURCE_DIR}/config/jsapi.config.json"
)

# 每次成功编译后，把前端目录复制到当前配置的目标目录。
# main.cpp 会从 EXE 所在目录拼出 resources/web/index.html 的路径。
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/web"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/resources/web"
    COMMENT "Deploying Web resources for ${PROJECT_NAME}"
    VERBATIM
)

# 安装包也要携带前端资源，否则只复制 EXE 和 DLL 时程序无法启动页面。
# Debug 和 Release 使用与顶层部署规则一致的目录结构。
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources/web/"
    DESTINATION "${PROJECT_NAME}/debug/${CMAKE_INSTALL_BINDIR}/resources/web"
    CONFIGURATIONS Debug)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources/web/"
    DESTINATION "${PROJECT_NAME}/${CMAKE_INSTALL_BINDIR}/resources/web"
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
