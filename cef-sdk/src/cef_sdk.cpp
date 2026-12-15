#include "cef_sdk/cef_sdk.h"

#include <functional>

#include "third_party/nlohmann/json.hpp"
#include "v8_handler.h"
#include "global.h"
#include "sdkapp.h"
#include "sdk_client.h"

// 这个文件是 SDK 对外 C API 的实现层。
//
// 业务工程只需要调用这里导出的函数。具体的 CEF 进程回调由 SdkApp，
// 浏览器生命周期由 SdkClient，JSAPI 消息转换由 sdk_ipc 分别负责。
// 这里还维护注册表，并在创建浏览器前完成配置绑定。

// ---------------------------------------------------------------------------
// C ABI 导出实现
// ---------------------------------------------------------------------------

extern "C" {

// 初始化 CEF，并区分 browser 主进程与 CEF 子进程。
int ce_sdk_init(int argc, char* argv[]) {
    // 1. CEF 在 Windows 下从进程命令行识别 renderer、GPU 等子进程。
    CE_SDK_UNUSED(argc, argv);

    // 2. 读取命令行中的命名空间和签名表，供 renderer 创建前端对象和参数校验逻辑。
    CefMainArgs main_args(::GetModuleHandleW(nullptr));
    global::g_ns_list.clear();
    std::string nsValue = common::getCmdSwitchValue(global::kNsSwitch);
    global::g_schema_json = common::getCmdSwitchValue(global::kSchemaSwitch);
    size_t start = 0;
    while (start < nsValue.length()) {
        size_t pos = nsValue.find(',', start);
        std::string item = (pos == std::string::npos)
            ? nsValue.substr(start)
            : nsValue.substr(start, pos - start); 
        if (!item.empty()) {
            global::g_ns_list.push_back(item);
        }
        if (pos == std::string::npos) {
            break;
        }
        start = pos + 1;
    }

    // 3. 创建 browser 和 renderer 共用的 CefApp 实例。
    global::g_app = new SdkApp();

    // 4. 让 CEF 判断当前进程是否为子进程。
    int exit_code = CefExecuteProcess(main_args, global::g_app, nullptr);
    if (exit_code >= 0) {
        // 子进程已经完成自己的 CEF 工作，直接返回退出码。
        return exit_code;
    }

    // 5. 当前进程是 browser 主进程，开始配置 CEF。
    CefSettings settings;
#ifdef _DEBUG
    settings.remote_debugging_port = 9222;
#endif
    // 6. 关闭沙箱，并由宿主消息循环驱动 CEF。
    settings.no_sandbox = true;
    settings.multi_threaded_message_loop = false;
    CefString(&settings.root_cache_path) = common::getExeDir() + L"\\ce_sdk_cache";
    // 7. 将 CEF 日志写入 EXE 目录，便于排查资源缺失和渲染失败。
    settings.log_severity = LOGSEVERITY_INFO;
    CefString(&settings.log_file) = common::getExeDir() + L"\\cef.log";

    // 8. 初始化 CEF。失败时返回正数，调用方应终止程序。
    if (!CefInitialize(main_args, settings, global::g_app, nullptr)) {
        return 1;
    }
    return -1;
}

// 声明一个前端命名空间，并在启动 renderer 时传递给它。
int ce_sdk_create_namespace(const char* ns) {
    // 1. 检查命名空间名称。
    if (!ns || !*ns) {
        return -1;
    }
    // 2. 加锁写入全局集合，避免并发注册时破坏状态。
    std::lock_guard<std::mutex> lock(global::g_mutex);
    global::g_namespaces.insert(ns);
    return 0;
}

// 将一个传统 JSAPI handler 注册到指定命名空间。
int ce_sdk_register_ns_handler(const char* ns, const char* method,
                            jsapi::ce_sdk_handler_fn fn,
                            void* user_data) {
    // 1. 检查命名空间、方法名和回调函数。
    if (!ns || !*ns || !method || !fn) {
        return -1;
    }
    // 2. 将 handler 保存到 browser 进程的注册表。
    std::string nsName = (ns && *ns) ? ns : global::kDefaultNs;
    // 3. 同时记录命名空间，供 renderer 生成对应的前端对象。
    std::lock_guard<std::mutex> lock(global::g_mutex);
    global::g_namespaces.insert(ns);
    global::g_handlers[nsName][method] = common::HandlerEntry{fn, user_data};
    return 0;
}

// 将一个传统 JSAPI handler 注册到默认的 native 命名空间。
int ce_sdk_register_handler(const char* method,
                            jsapi::ce_sdk_handler_fn fn,
                            void* user_data) {
    // 1. 转发到默认的 native 命名空间。
    return ce_sdk_register_ns_handler(global::kDefaultNs, method, fn, user_data);
}

// 注册带参数类型描述的 JSAPI 方法，供类式注册宏内部调用。
int ce_sdk_register_method(const char* ns, const char* method, 
    int param_count, const int* types, jsapi::ce_sdk_handler_fn fn, void* user_data) {
    // 1. 检查方法和回调函数。
    if (!method || !fn) {
        return -1;
    }
    if (param_count > 0 && !types) {
        return -1;
    }
    // 2. 规范化命名空间。空命名空间使用默认节点 native。
    std::string nsName = (ns && *ns) ? ns : global::kDefaultNs;

    // 3. 保存回调、用户数据和参数类型，供 browser 转换参数并生成 renderer 签名。
    common::HandlerEntry entry;
    entry.fn = fn;
    entry.user_data = user_data;
    if (param_count > 0) {
        entry.params.assign(types, types + param_count);
    }
    // 4. 加锁更新注册表和命名空间集合。
    std::lock_guard<std::mutex> lock(global::g_mutex);
    global::g_namespaces.insert(nsName);
    global::g_handlers[nsName][method] = entry;
    return 0;
}

// 登记一个类式 JSAPI 模块的绑定函数。
void ce_sdk_register_module(const char* name, void (*bind)(const char* ns)) {
    // 1. 忽略不完整的静态注册信息。
    if (!name || !*name || !bind) {
        return;
    }
    // 2. 保存“类名 -> 绑定函数”，配置加载时再绑定到实际二级命名空间。
    std::lock_guard<std::mutex> lock(global::g_mutex);
    global::g_module_binders[name] = bind;
}

// 登记类式 JSAPI 的父子模块关系，用于构建多级命名空间。
void ce_sdk_register_submodule(const char* parent_class,
                               const char* child_class) {
    // 1. 检查父类名和子类名。
    if (!parent_class || !*parent_class || !child_class || !*child_class) {
        return;
    }
    // 2. 只保存父子关系，完整路径在配置加载时递归拼接。
    std::lock_guard<std::mutex> lock(global::g_mutex);
    global::g_submodule_parents[child_class] = parent_class;
}

// 读取 JSAPI 配置，并把已登记的 C++ 模块绑定到前端命名空间。
int ce_sdk_load_config(const char* path) {
    static std::once_flag flag;
    static int result = -1;
    std::call_once(flag, [&] {
        // 1. 确定配置文件路径。空路径表示 EXE 旁的默认文件。
        std::string cfg_path = (path && *path)
            ? std::string(path)
            : (common::getExeDirA() + "\\jsapi.config.json");

        // 2. 读取文件内容，文件不存在或内容为空时返回失败。
        std::string content;
        try {
            content = common::readFile(cfg_path);
        } catch (...) {
            result = -1;
            return;
        }
        if (content.empty()) {
            result = -1;
            return;
        }

        // 3. 解析 JSON。解析失败统一转换为失败返回值。
        nlohmann::json j = nlohmann::json::parse(content, nullptr, /*allow_exceptions=*/false);
        if (j.is_discarded()) {
            result = -1;
            return;
        }

        // 4. 以当前 EXE/DLL 的基础名选择配置中的模块节点。
        std::string module = common::getModuleBaseNameA();
        if (!j.contains(module) || !j[module].is_object()) {
            result = -1;
            return;
        }

        // 5. 遍历类名到命名空间的映射，并递归绑定父模块和子模块。
        int bound = 0;
        std::function<void(const std::string&, const std::string&)> bindRecursive;
        // 6. 递归绑定一个模块及其所有子模块。
        bindRecursive = [&](const std::string& cls, const std::string& ns) {
            // 1. 查找当前类的绑定函数，并收集直接子类。
            jsapi::ce_sdk_bind_fn bfn = nullptr;
            std::vector<std::string> children;
            {
                std::lock_guard<std::mutex> lock(global::g_mutex);
                auto it = global::g_module_binders.find(cls);
                if (it != global::g_module_binders.end()) bfn = it->second;
                for (const auto& [child, parent] : global::g_submodule_parents) {
                    if (parent == cls) {
                        children.push_back(child);
                    }
                }
            }
            if (!bfn) {
                return;
            }
            // 2. 绑定当前类的方法。
            bfn(ns.c_str());
            ++bound;
            // 3. 按完整命名空间递归绑定子类。
            for (const auto& child : children) {
                bindRecursive(child, ns + "." + child);
            }
        };

        // 7. 支持字符串和字符串数组两种命名空间配置形式。
        for (auto& [className, nsVal] : j[module].items()) {
            if (nsVal.is_string()) {
                for (const auto& ns : common::splitNs(nsVal.get<std::string>())) {
                    bindRecursive(className, ns);
                }
            } else if (nsVal.is_array()) {
                for (const auto& e : nsVal) {
                    if (e.is_string()) {
                        bindRecursive(className, e.get<std::string>());
                    }
                }
            }
        }
        result = (bound > 0) ? 0 : -1;
    });
    return result;
}

// 在宿主 Win32 窗口中创建 CEF 浏览器，并加载初始 URL。
int ce_sdk_create_browser(void* parent_hwnd, const char* url) {
    // 1. 浏览器创建前自动加载默认 JSAPI 配置。
    ce_sdk_load_config(nullptr);
    if (!parent_hwnd || !url) {
        return -1;
    }

    // 2. 将 C ABI 的 void* 还原为 Win32 HWND，并读取客户区大小。
    HWND hwnd = reinterpret_cast<HWND>(parent_hwnd);
    RECT rect;
    GetClientRect(hwnd, &rect);
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (w <= 0) w = 800;
    if (h <= 0) h = 600;

    // 3. 配置子窗口模式的浏览器窗口。
    CefWindowInfo window_info;
    window_info.SetAsChild(hwnd, CefRect(0, 0, w, h));

    // 4. 创建客户端回调对象并启动浏览器。
    CefBrowserSettings browser_settings;
    global::g_client = new SdkClient();

    if (!CefBrowserHost::CreateBrowser(window_info, global::g_client,
                                       CefString(url), browser_settings,
                                       nullptr, nullptr)) {
        return -2;
    }
    return 0;
}

// 通知 CEF 宿主窗口尺寸发生变化。
void ce_sdk_on_size(int width, int height) {
    // 1. 当前使用 windowed child 模式，CEF 从宿主窗口重新获取客户区大小。
    CE_SDK_UNUSED(width, height);
    if (!global::g_browser) {
        return;
    }
    // 2. 浏览器存在时通知 CEF 重新布局内嵌子窗口。
    global::g_browser->GetHost()->WasResized();
}

// 在外部消息泵模式下推进一次 CEF 工作循环。
void ce_sdk_do_work(void) {
    // 1. 执行一轮 CEF 消息处理。
    CefDoMessageLoopWork();
}

// 在当前浏览器的主 frame 中异步执行一段 JavaScript。
void ce_sdk_execute_js(const char* code) {
    // 1. 浏览器或脚本为空时直接返回。
    if (!global::g_browser || !code) {
        return;
    }
    CefRefPtr<CefFrame> frame = global::g_browser->GetMainFrame();
    frame->ExecuteJavaScript(CefString(code), frame->GetURL(), 0);
}

// 关闭浏览器并释放 SDK 持有的 CEF 资源。
void ce_sdk_shutdown(void) {
    // 1. 请求关闭浏览器，并清空浏览器句柄。
    if (global::g_browser) {
        global::g_browser->GetHost()->CloseBrowser(true);
        global::g_browser = nullptr;
    }
    // 2. 释放客户端和应用对象引用。
    global::g_client = nullptr;
    // 3. 退出 CEF。
    CefShutdown();
    global::g_app = nullptr;
}

}  // extern "C"
