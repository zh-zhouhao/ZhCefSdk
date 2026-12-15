#ifndef CE_SDK_H
#define CE_SDK_H

#include "cef_sdk/export.h"
#include "cef_sdk/jsapi.h"

#ifdef __cplusplus
extern "C" {
#endif

// handler 返回结果的最大字节数，包含结尾的 '\0'。
#define CE_SDK_MAX_RESULT 16384

// 初始化 CEF，并区分 browser 主进程与 CEF 子进程。
// 返回 >= 0 时，调用方应立即返回该退出码。
// 返回 < 0 时，表示 browser 主进程初始化成功。
CE_SDK_API int ce_sdk_init(int argc, char* argv[]);

// 将 JSAPI handler 注册到默认的 native 命名空间。
// 必须在 ce_sdk_create_browser 前调用，成功返回 0，参数非法返回 -1。
CE_SDK_API int ce_sdk_register_handler(const char* method,
                                       jsapi::ce_sdk_handler_fn fn,
                                       void* user_data);

// 在 parent_hwnd 指定的 Win32 父窗口中创建浏览器并加载 url。
// 支持 http、https、file 和 data URL，成功返回 0，失败返回负值。
CE_SDK_API int ce_sdk_create_browser(void* parent_hwnd, const char* url);

// 通知 SDK 宿主窗口尺寸发生变化，通常在 WM_SIZE 或 resize 事件中调用。
CE_SDK_API void ce_sdk_on_size(int width, int height);

// 在外部消息泵模式下推进一次 CEF 消息循环，建议由宿主每 10ms 调用一次。
CE_SDK_API void ce_sdk_do_work(void);

// 在浏览器主 frame 中执行 JavaScript，不等待脚本返回值。
// 必须在 UI 线程且 browser 已创建后调用。
CE_SDK_API void ce_sdk_execute_js(const char* code);

// 关闭浏览器并清理 CEF 资源，宿主程序退出前调用。
CE_SDK_API void ce_sdk_shutdown(void);

// 将 JSAPI handler 注册到指定命名空间，ns 为空时使用 native。
CE_SDK_API int ce_sdk_register_ns_handler(const char* ns, const char* method,
                                          jsapi::ce_sdk_handler_fn fn,
                                          void* user_data);

// 显式声明一个命名空间，使前端能够取得没有 handler 的空节点。
CE_SDK_API int ce_sdk_create_namespace(const char* ns);

// 读取类式 JSAPI 配置并完成模块绑定。
// path 为空时读取 EXE 同目录的 jsapi.config.json，成功返回 0，失败返回负值。
CE_SDK_API int ce_sdk_load_config(const char* path);

#ifdef __cplusplus
}
#endif

// 类式 JSAPI 注册说明
//
// 1. 业务类继承 ce_sdk_module<T>。
// 2. CE_SDK_MODULE(T) 声明类名并完成静态注册。
// 3. CE_JS_REGISTER_FUNC 注册类中的方法。
// 4. 配置文件把类名映射到二级节点，例如 TextModule -> text。
// 5. CE_JS_REGISTER_OBJ 在父类中声明子类，形成多级节点。
//
// 示例调用路径：
//   TextModule -> window.text.normalizeTitle(...)
//   MathModule -> window.math.multiply(...)
//   GeometryModule -> window.math.GeometryModule.squareArea(...)
//   SolidGeometryModule -> window.math.GeometryModule.SolidGeometryModule.cubeVolume(...)
//
// 方法注册宏放在方法实现之后，因为宏需要取得方法地址。


#endif /* CE_SDK_H */
