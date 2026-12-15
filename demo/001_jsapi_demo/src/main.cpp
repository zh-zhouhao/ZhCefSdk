// 001_jsapi_demo/src/main.cpp
//
// 这是一个最小的 CEF 宿主程序，同时也是 JSAPI 注册示例。程序完成的事情
// 可以按下面的顺序理解：
//
//   1. 注册 C++ 模块和方法，让 SDK 知道哪些函数可以被 JavaScript 调用。
//   2. 初始化 cef_sdk，并创建一个 Win32 窗口承载 CEF 浏览器。
//   3. 加载 EXE 旁边的 resources/web/index.html。
//   4. 在消息循环中持续驱动 CEF，等待页面按钮触发 JSAPI 调用。
//
// 本工程只依赖 SDK 的公共头文件和导入库，不直接包含 CEF 源码或 CEF 头文件。
// CEF 的进程管理、JavaScript 到 C++ 的消息转发和对象注入都由 cef_sdk 负责。

#include <cef_sdk/cef_sdk.h>

#include <windows.h>

#include <filesystem>
#include <string>

using namespace jsapi;

// ce_sdk_module、ce_sdk_args、ce_sdk_result 等类型，以及注册宏都由公共头文件提供。
// 本示例使用文本、数学和任务三个模块演示常见参数类型与多级节点。

// ===========================================================================
// 1. 业务逻辑：定义本工程提供给页面的 JSAPI
//
// 每个模块都是 ce_sdk_module<T> 的派生类。CE_SDK_MODULE(T) 为模块提供类名
// 和自注册信息，CE_JS_REGISTER_FUNC 为模块增加可调用的方法，
// CE_JS_REGISTER_OBJ 为模块增加子对象。
//
// 页面上的二级对象名称来自 config/jsapi.config.json。例如配置把
// TextModule 映射成 text 后，页面即可调用 window.text.normalizeTitle(...)。
// 更深层的对象由 C++ 父类通过 CE_JS_REGISTER_OBJ 声明，形成
// window.math.GeometryModule.SolidGeometryModule.cubeVolume(...) 这样的调用路径。
//
// 注册宏放在方法实现之后。宏需要取得方法地址，MSVC 下将方法声明和定义
// 拆开时容易产生访问权限或地址解析问题，因此示例采用“先实现、后注册”的布局。
// ===========================================================================

// 类一：文本模块。配置文件把它映射到 window.text。
class TextModule : public ce_sdk_module<TextModule> {
public:
    CE_SDK_MODULE(TextModule);   // 声明模块名，并完成一次模块自注册

private:
    // 规范化文档标题，并返回处理后的标题和字符数。
    static void normalizeTitle(void* pThis, ce_sdk_js_env* jsEnv,
                               const ce_sdk_args& argList,
                               ce_sdk_result& retVal,
                               ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的上下文参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取标题并去除首尾空白。
        std::string title = argList.string(0);
        const size_t begin = title.find_first_not_of(" \t\r\n");
        const size_t end = title.find_last_not_of(" \t\r\n");
        title = begin == std::string::npos
            ? std::string()
            : title.substr(begin, end - begin + 1);
        // 3. 返回规范化结果和标题长度。
        retVal.object()
            .set("title", title)
            .set("length", static_cast<long long>(title.size()));
    }

public:
    // 2 表示注册的参数总数，其中包含最后的 callback；STR 表示业务参数是字符串。
    // 页面调用形式是 text.normalizeTitle("标题", callback)。
    CE_JS_REGISTER_FUNC(normalizeTitle, 2, STR|_CALLBACK);
};

// 类二：数学模块。配置文件把它映射到 window.math。
class MathModule : public ce_sdk_module<MathModule> {
public:
    CE_SDK_MODULE(MathModule);
    // GeometryModule 是 C++ 中另一个独立模块类，挂在 MathModule 下面形成 math.GeometryModule。
    // 宏中的 1 和 OBJECT 是当前接口保留的对象节点描述参数，父子关系由类名建立。
    CE_JS_REGISTER_OBJ(GeometryModule, 1, OBJECT);

private:
    // 计算两个数字的乘积，并返回包含输入值和结果的对象。
    static void multiply(void* pThis, ce_sdk_js_env* jsEnv,
                         const ce_sdk_args& argList, ce_sdk_result& retVal,
                         ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的上下文参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取两个数字参数。
        double a = argList.number(0);
        double b = argList.number(1);
        // 3. 构造 {a, b, product} 结果对象。
        retVal.object().set("a", a).set("b", b).set("product", a * b);
    }

    // 计算第 n 个斐波那契数，并返回输入值和计算结果。
    static void fibonacci(void* pThis, ce_sdk_js_env* jsEnv,
                          const ce_sdk_args& argList,
                          ce_sdk_result& retVal,
                          ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的上下文参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取整数参数并将负数归一化为 0。
        long long n = argList.integer(0);
        if (n < 0) n = 0;
        // 3. 使用迭代方式计算第 n 个斐波那契数。
        long long a = 0, b = 1;
        for (long long i = 0; i < n; ++i) {
            long long next = a + b;
            a = b;
            b = next;
        }
        // 4. 构造结果对象。
        retVal.object().set("n", n).set("fibonacci", a);
    }

public:
    // DOUBLE | DOUBLE 描述两个数字参数，INT 描述一个整数参数。
    // 两个方法都通过最后一个 callback 把结果异步交还给页面。
    CE_JS_REGISTER_FUNC(multiply, 3, DOUBLE | DOUBLE|_CALLBACK);
    CE_JS_REGISTER_FUNC(fibonacci, 2, INT|_CALLBACK);
};

// 类二-1：三级节点模块。它挂在 MathModule 下，页面路径为 math.GeometryModule。
// 子模块仍然是完整的 ce_sdk_module，因此可以继续声明自己的方法和子模块。
class GeometryModule : public ce_sdk_module<GeometryModule> {
public:
    CE_SDK_MODULE(GeometryModule);
    // 再挂载一个 SolidGeometryModule，形成 math.GeometryModule.SolidGeometryModule。
    // 这里同样只需要指定子类名，节点会沿父类路径继续级联。
    CE_JS_REGISTER_OBJ(SolidGeometryModule, 1, OBJECT);

private:
    // 计算正方形面积，并通过 callback 返回结果对象。
    static void squareArea(void* pThis, ce_sdk_js_env* jsEnv,
                           const ce_sdk_args& argList,
                           ce_sdk_result& retVal,
                           ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的上下文参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取数字参数。
        double a = argList.number(0);
        // 3. 构造正方形面积结果。
        retVal.object().set("area", a * a);
    }

public:
    // JS 调用 math.GeometryModule.squareArea(5, callback)。
    CE_JS_REGISTER_FUNC(squareArea, 2, DOUBLE|_CALLBACK);
};

// 类二-2：立体几何模块。它由 GeometryModule 注册，页面路径为
// math.GeometryModule.SolidGeometryModule。
class SolidGeometryModule : public ce_sdk_module<SolidGeometryModule> {
public:
    CE_SDK_MODULE(SolidGeometryModule);

private:
    // 计算立方体体积，并通过 callback 返回结果对象。
    static void cubeVolume(void* pThis, ce_sdk_js_env* jsEnv,
                           const ce_sdk_args& argList,
                           ce_sdk_result& retVal,
                           ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的上下文参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取数字参数。
        double a = argList.number(0);
        // 3. 构造立方体体积结果。
        retVal.object().set("volume", a * a * a);
    }

public:
    // JS 调用 math.GeometryModule.SolidGeometryModule.cubeVolume(3, callback)。
    CE_JS_REGISTER_FUNC(cubeVolume, 2, DOUBLE|_CALLBACK);
};

// 类三：任务模块。配置文件把它映射到 window.task。
class TaskModule : public ce_sdk_module<TaskModule> {
public:
    CE_SDK_MODULE(TaskModule);

private:
    // 接收任务标题和 JSON 元数据，返回任务创建结果。
    static void createTask(void* pThis, ce_sdk_js_env* jsEnv,
                            const ce_sdk_args& argList,
                            ce_sdk_result& retVal,
                            ce_sdk_exception& jsException) {
        // 1. 忽略本示例不使用的上下文参数。
        CE_SDK_UNUSED(pThis, jsEnv, jsException);
        // 2. 读取任务标题和 JSON 元数据。
        std::string title = argList.string(0);
        const std::string metadata = argList.raw(1);
        // 3. 返回任务创建确认信息。
        retVal.object()
            .set("created", true)
            .set("title", title)
            .set_raw("metadata", metadata);
    }

public:
    // 页面调用 task.createTask("整理 SDK 示例", {priority: "normal"}, callback)。
    CE_JS_REGISTER_FUNC(createTask, 3, STR|JSON|_CALLBACK);
};

// 获取当前 EXE 所在目录，供资源定位使用。
static std::filesystem::path ExecutableDirectory() {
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
static std::string FileUrl(const std::filesystem::path& path) {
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

// ===========================================================================
// 2. Win32 窗口 + CEF 消息循环
//
// CEF 在这里使用外部消息泵模式。Win32 消息循环负责接收窗口消息，
// WM_TIMER 中调用 ce_sdk_do_work()，让 SDK 有机会处理浏览器和进程间消息。
// ===========================================================================

static HWND g_hwnd = nullptr;

// 处理宿主窗口消息，并驱动 CEF 浏览器消息泵。
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        // 1. 通知 SDK 浏览器区域尺寸发生变化。
        ce_sdk_on_size(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_TIMER:
        // 2. 定时驱动 CEF 外部消息循环。
        ce_sdk_do_work();
        return 0;
    case WM_DESTROY:
        // 3. 通知主消息循环退出。
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

// 创建 Win32 宿主窗口，初始化 SDK，加载页面并运行消息循环。
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    // 1. 注册 Win32 窗口类。
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"cef_001_jsapi_demo_window";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);

    // 2. 创建 CEF 宿主窗口。
    g_hwnd = CreateWindowW(
        L"cef_001_jsapi_demo_window", L"001_jsapi_demo（CMake find_package 链接 cef_sdk.dll）",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 900, 600,
        nullptr, nullptr, hInstance, nullptr);
    if (!g_hwnd) return 1;

    // 3. 初始化 SDK。子进程返回非负退出码，主进程继续执行。
    int code = ce_sdk_init(0, nullptr);
    if (code >= 0) return code;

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
                    L"001_jsapi_demo", MB_OK | MB_ICONERROR);
        ce_sdk_shutdown();
        return 1;
    }

    // 5. 将本地路径转换成 URL，并创建 CEF 浏览器。
    const std::string url = FileUrl(index_path);
    if (ce_sdk_create_browser(g_hwnd, url.c_str()) != 0) {
        MessageBoxW(g_hwnd, L"创建浏览器失败",
                    L"001_jsapi_demo", MB_OK | MB_ICONERROR);
        ce_sdk_shutdown();
        return 1;
    }

    // 6. 创建定时器，驱动外部消息泵。
    SetTimer(g_hwnd, 1, 10, nullptr);

    // 7. 运行 Win32 消息循环。
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    // 8. 消息循环结束后关闭浏览器和 CEF 资源。
    ce_sdk_shutdown();
    return 0;
}
