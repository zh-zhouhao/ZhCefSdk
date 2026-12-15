# 这个子目录生成独立的 Windows GUI 双向调用示例。
project(002_bidirectional_demo VERSION 1.0.0 LANGUAGES CXX)

# 前端资源作为工程文件展示，构建后复制到 EXE 旁边。
set(web_resources
    resources/web/index.html
    resources/web/css/app.css
    resources/web/js/app.js
)

# WIN32 使用 WinMain 作为程序入口。
add_executable(${PROJECT_NAME} WIN32
    src/main.cpp
    config/jsapi.config.json
    ${web_resources}
)

# 在 IDE 中按 resources 目录展示前端文件。
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    PREFIX "resources"
    FILES ${web_resources})
# HTML、CSS 和 JS 不参与 C++ 编译。
set_source_files_properties(${web_resources} PROPERTIES HEADER_FILE_ONLY TRUE)

# 复用顶层的 SDK 链接、CEF 运行时部署和 JSAPI 配置复制规则。
configure_cef_sdk_demo(
    ${PROJECT_NAME}
    "${CMAKE_CURRENT_SOURCE_DIR}/config/jsapi.config.json"
)

# 编译完成后复制页面资源，main.cpp 会从 EXE 目录加载 index.html。
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/web"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/resources/web"
    COMMENT "Deploying Web resources for ${PROJECT_NAME}"
    VERBATIM
)

# 安装包需要同时包含页面资源，Debug 和 Release 使用独立目录。
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources/web/"
    DESTINATION "${PROJECT_NAME}/debug/${CMAKE_INSTALL_BINDIR}/resources/web"
    CONFIGURATIONS Debug)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources/web/"
    DESTINATION "${PROJECT_NAME}/${CMAKE_INSTALL_BINDIR}/resources/web"
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
