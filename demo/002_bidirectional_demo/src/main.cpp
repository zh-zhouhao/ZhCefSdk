// 002_bidirectional_demo/src/main.cpp
//
// 只使用 cef_sdk 公共接口演示两条完整链路：
//   1. JS -> C++ -> JS callback
//   2. C++ -> JS -> C++ return -> JS callback
//
// ce_sdk_execute_js() 是单向执行接口，没有同步返回值。第二条链路通过 requestId
// 关联请求，并让 JS 调用 bridge.returnToCpp(...) 把结果异步送回 C++。

#include <cef_sdk/cef_sdk.h>

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <string>
#include <unordered_set>

using namespace jsapi;

namespace {

constexpr UINT kCefWorkTimerId = 1;
constexpr UINT kMenuCallJs = 1001;

HWND g_hwnd = nullptr;
bool g_page_ready = false;
std::atomic<int> g_next_request_id{1};
std::unordered_set<int> g_pending_js_calls;

// 获取当前 EXE 所在目录，供前端资源定位使用。
std::filesystem::path ExecutableDirectory() {
    // 1. 读取当前模块的完整路径。
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(
        nullptr, path.data(), static_cast<DWORD>(path.size()));
    // 2. 校验系统调用结果。
    if (length == 0 || length >= static_cast<DWORD>(path.size())) {
        return {};
    }
    // 3. 截取路径中的目录部分。
    path.resize(length);
    return std::filesystem::path(path).parent_path();
}

// 将 Windows 文件路径转换成 CEF 可以加载的 file:/// URL。
std::string FileUrl(const std::filesystem::path& path) {
    // 1. 将路径转换为 UTF-8，并统一使用正斜杠。
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string utf8_path = path.u8string();
    for (char& c : utf8_path) {
        if (c == '\\') {
            c = '/';
        }
    }

    // 2. 保留 URL 安全字符，对其他字节进行百分号编码。
    std::string url = "file:///";
    url.reserve(url.size() + utf8_path.size());
    for (const unsigned char c : utf8_path) {
        const bool unreserved =
            (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~' ||
            c == '/' || c == ':';
        if (unreserved) {
            url.push_back(static_cast<char>(c));
        } else {
            url.push_back('%');
            url.push_back(kHex[(c >> 4) & 0x0F]);
            url.push_back(kHex[c & 0x0F]);
        }
    }
    return url;
}

// 获取当前本地时间，并格式化为带毫秒的日志字符串。
std::string CurrentLocalTime() {
    // 1. 读取本地系统时间。
    SYSTEMTIME time{};
    GetLocalTime(&time);
    // 2. 按固定格式写入文本缓冲区。
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer),
                  "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  time.wYear, time.wMonth, time.wDay,
                  time.wHour, time.wMinute, time.wSecond,
                  time.wMilliseconds);
    return buffer;
}

// 从原生菜单发起 C++ 到 JavaScript 的调用，并等待 JS 通过 requestId 返回结果。
void CallJavaScriptFromCpp() {
    // 1. 确认页面已经完成 JSBridge 初始化。
    if (!g_page_ready) {
        MessageBoxW(g_hwnd,
                    L"页面尚未完成 JSBridge 初始化，请稍后再试。",
                    L"002_bidirectional_demo",
                    MB_OK | MB_ICONINFORMATION);
        return;
    }

    // 2. 分配请求 ID，并记录待返回请求。
    const int request_id = g_next_request_id.fetch_add(1);
    g_pending_js_calls.insert(request_id);

    // 3. 构造传给 JavaScript 的 JSON payload。
    const std::string sent_at = CurrentLocalTime();
    const std::string payload =
        "{\"message\":\"来自 C++ 的计算请求\","
        "\"numbers\":[6,7],"
        "\"sentAt\":\"" + json_escape(sent_at) + "\"}";

    // 4. 生成脚本并通过 SDK 执行，结果由 bridge.returnToCpp 异步返回。
    const std::string script =
        "window.cppCallDemo.receiveFromCpp(" +
        std::to_string(request_id) + "," + payload + ");";
    ce_sdk_execute_js(script.c_str());
}

class BridgeModule : public ce_sdk_module<BridgeModule> {
public:
    CE_SDK_MODULE(BridgeModule);

private:
    // 接收页面就绪通知，允许原生菜单开始调用 JavaScript。
    static void pageReady(void* pThis,
                          ce_sdk_js_env* jsEnv,
                          const ce_sdk_args& argList,
                          ce_sdk_result& retVal,
                          ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的回调参数。
        CE_SDK_UNUSED(pThis, jsEnv, argList, jsException);
        // 2. 标记页面已经准备完成。
        g_page_ready = true;
        // 3. 返回状态和下一步操作提示。
        retVal.object()
            .set("ready", true)
            .set("message", "C++ 已确认页面 JSBridge 就绪")
            .set("next", "请点击窗口菜单：双向调用 -> C++ 调用 JS（等待返回）");
    }

    // 接收 JavaScript 文本，生成 C++ 处理结果并通过 callback 返回。
    static void echo(void* pThis,
                     ce_sdk_js_env* jsEnv,
                     const ce_sdk_args& argList,
                     ce_sdk_result& retVal,
                     ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的回调参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取 JavaScript 传入的字符串。
        const std::string input = argList.string(0);
        // 3. 构造返回对象和处理时间。
        retVal.object()
            .set("direction", "JS -> C++ -> JS callback")
            .set("input", input)
            .set("cppResult", "C++ 收到：" + input)
            .set("handledAt", CurrentLocalTime());
    }

    // 接收 JavaScript 返回的 requestId 和 JSON 结果，并更新原生窗口状态。
    static void returnToCpp(void* pThis,
                            ce_sdk_js_env* jsEnv,
                            const ce_sdk_args& argList,
                            ce_sdk_result& retVal,
                            ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的回调参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取 requestId 和原始 JSON 结果。
        const int request_id = static_cast<int>(argList.integer(0));
        const std::string js_result = argList.raw(1);
        // 3. 删除待返回请求，并判断 requestId 是否匹配。
        const bool matched = g_pending_js_calls.erase(request_id) == 1;

        // 4. 输出调试日志并更新窗口标题。
        const std::string debug_message =
            "[002_bidirectional_demo] JS returned requestId=" +
            std::to_string(request_id) + ", result=" + js_result + "\n";
        OutputDebugStringA(debug_message.c_str());

        const std::wstring title =
            L"002_bidirectional_demo - C++ 已收到 JS 返回，requestId=" +
            std::to_wstring(request_id);
        SetWindowTextW(g_hwnd, title.c_str());

        // 5. 把接收状态返回给 JavaScript。
        retVal.object()
            .set("accepted", matched)
            .set("requestId", request_id)
            .set("cppReceivedAt", CurrentLocalTime())
            .set_raw("jsResult", js_result);
    }

public:
    CE_JS_REGISTER_FUNC(pageReady, 1, _CALLBACK);
    CE_JS_REGISTER_FUNC(echo, 2, STR | _CALLBACK);
    CE_JS_REGISTER_FUNC(returnToCpp, 3, INT | JSON | _CALLBACK);
};

// 创建包含“C++ 调用 JS”命令的窗口菜单。
void CreateApplicationMenu(HWND hwnd) {
    // 1. 创建菜单栏和示例子菜单。
    HMENU menu_bar = CreateMenu();
    HMENU demo_menu = CreatePopupMenu();
    // 2. 添加菜单项并挂到窗口。
    AppendMenuW(demo_menu, MF_STRING, kMenuCallJs,
                L"C++ 调用 JS（等待返回）");
    AppendMenuW(menu_bar, MF_POPUP,
                reinterpret_cast<UINT_PTR>(demo_menu), L"双向调用");
    SetMenu(hwnd, menu_bar);
}

// 处理菜单、窗口尺寸、CEF 定时器和窗口销毁消息。
LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_COMMAND:
        // 1. 响应原生菜单命令。
        if (LOWORD(wparam) == kMenuCallJs) {
            CallJavaScriptFromCpp();
            return 0;
        }
        break;
    case WM_SIZE:
        // 2. 通知 CEF 浏览器区域尺寸变化。
        ce_sdk_on_size(LOWORD(lparam), HIWORD(lparam));
        return 0;
    case WM_TIMER:
        // 3. 定时驱动 CEF 外部消息循环。
        if (wparam == kCefWorkTimerId) {
            ce_sdk_do_work();
        }
        return 0;
    case WM_DESTROY:
        // 4. 停止定时器并退出 Win32 消息循环。
        KillTimer(hwnd, kCefWorkTimerId);
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

}  // namespace

// 创建窗口和浏览器，运行双向调用示例的主消息循环。
int WINAPI WinMain(HINSTANCE instance,
                   HINSTANCE previous_instance,
                   LPSTR command_line,
                   int show_command) {
    CE_SDK_UNUSED(previous_instance, command_line, show_command);

    // 1. 注册 Win32 窗口类。
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = WndProc;
    window_class.hInstance = instance;
    window_class.lpszClassName = L"cef_002_bidirectional_demo_window";
    window_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    if (!RegisterClassW(&window_class)) {
        return 1;
    }

    // 2. 创建宿主窗口并添加示例菜单。
    g_hwnd = CreateWindowW(
        window_class.lpszClassName,
        L"002_bidirectional_demo - CEF 双向调用与返回",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 980, 720,
        nullptr, nullptr, instance, nullptr);
    if (!g_hwnd) {
        return 1;
    }
    CreateApplicationMenu(g_hwnd);

    // 3. 初始化 SDK。CEF 子进程直接返回，browser 主进程继续执行。
    const int init_result = ce_sdk_init(0, nullptr);
    if (init_result >= 0) {
        return init_result;
    }

    // 4. 显示窗口并定位前端入口文件。
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    const std::filesystem::path index_path =
        ExecutableDirectory() / L"resources" / L"web" / L"index.html";
    std::error_code file_error;
    if (!std::filesystem::is_regular_file(index_path, file_error)) {
        const std::wstring message =
            L"找不到前端入口文件：\n" + index_path.wstring();
        MessageBoxW(g_hwnd, message.c_str(),
                    L"002_bidirectional_demo", MB_OK | MB_ICONERROR);
        ce_sdk_shutdown();
        return 1;
    }

    // 5. 转换本地路径并创建 CEF 浏览器。
    const std::string url = FileUrl(index_path);
    if (ce_sdk_create_browser(g_hwnd, url.c_str()) != 0) {
        MessageBoxW(g_hwnd, L"创建 CEF 浏览器失败。",
                    L"002_bidirectional_demo", MB_OK | MB_ICONERROR);
        ce_sdk_shutdown();
        return 1;
    }

    // 6. 创建定时器，驱动外部消息泵。
    SetTimer(g_hwnd, kCefWorkTimerId, 10, nullptr);

    // 7. 运行 Win32 消息循环。
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    // 8. 消息循环结束后清理 CEF 资源。
    ce_sdk_shutdown();
    return static_cast<int>(message.wParam);
}
