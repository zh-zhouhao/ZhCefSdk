# CEF 混合 UI 框架产品化重构方案

> 文档版本：V1.0  
> 编写日期：2026-10-24  
> 适用范围：公司 Windows C++ 桌面产品  
> 目标定位：原生 C++ 软件为主体，CEF 作为按需嵌入的 Web UI 容器，而不是开发一款浏览器。

## 1. 背景

当前 `cef-sdk` 已经完成以下最小闭环：

- 初始化 CEF 和执行子进程分流；
- 在 Win32 HWND 中创建一个 CEF 子窗口；
- 由宿主驱动消息循环；
- 页面 JavaScript 通过 IPC 调用 C++ handler；
- C++ 返回 JSON 到页面 callback；
- C++ 可以向主 frame 单向执行 JavaScript；
- 通过 CMake 构建、安装和部署 CEF 运行时。

当前实现适合作为技术验证，但仍是单 Browser、全局状态、弱安全边界的 Demo 型封装。公司产品需要的不是完整浏览器，而是一套能够在原生软件中安全、稳定地引入前端页面的混合 UI 基础设施。

本方案将框架定义为：

> 面向 C++ 桌面产品的 Native + Web 混合 UI 框架。产品继续使用原生窗口、原生业务逻辑和原生生命周期，仅在设置中心、数据看板、AI 对话、复杂表单、富文本、可视化等适合 Web 技术的区域嵌入 CEF 页面。

## 2. 建设目标

### 2.1 业务目标

1. 产品可以像使用原生控件一样创建、布局、显示、隐藏和关闭 WebView。
2. 同一个 C++ 程序可以创建多个互相独立的 WebView。
3. 原生页面和 Web 页面可以在同一个窗口内容区按需切换。
4. 前端只负责界面和交互，核心业务能力仍由 C++ 服务提供。
5. C++ 与页面之间具备类型明确、异步、安全、可诊断的双向通信。
6. 前端资源可以随产品安装包发布、版本化、校验和更新。
7. CEF 的多进程、线程、运行时部署和升级细节不暴露给业务产品。
8. 框架可以被 Win32、MFC、Qt 等不同 C++ 产品复用。

### 2.2 工程目标

- 生命周期正确：初始化、创建、关闭、退出顺序符合 CEF 要求。
- 默认安全：页面、frame、模块和方法均受权限控制。
- API 稳定：公共接口不暴露 CEF 类型，升级 CEF 不要求业务代码同步修改。
- 异步优先：不阻塞 CEF UI 线程和产品 UI 线程。
- 可测试：生命周期、Bridge、安全和资源加载都能自动化验证。
- 可观测：具备统一日志、错误、调用链和崩溃信息。
- 可发布：Debug/Release 包、自检工具、符号和版本信息完整。

### 2.3 非目标

本框架默认不建设以下浏览器产品能力：

- 地址栏、书签、标签页和用户自由输入 URL；
- 通用浏览器扩展体系；
- 完整浏览历史产品界面；
- 面向任意互联网网页开放本地原生能力；
- 对 CEF 所有接口进行一比一包装。

如产品确有下载、打印、Cookie、网络拦截等需求，应作为受控组件按需启用，而不是演进成通用浏览器。

## 3. 典型使用场景

### 3.1 整个窗口内容区使用 Web 页面

```text
原生窗口
├─ 原生标题栏
├─ 原生菜单/工具栏
└─ CEF WebView 内容区
```

适用于设置中心、AI 对话、管理后台、复杂工作台等页面。

### 3.2 原生页面嵌入局部 Web 区域

```text
原生窗口
├─ 原生导航树
├─ WebView 图表/编辑器区域
└─ 原生状态栏
```

适用于图表、富文本、地图、流程图、报表等组件。

### 3.3 原生页面与 Web 页面动态切换

```text
HybridContentHost
├─ NativePanel
└─ WebViewPanel
```

切换只改变内容区显示模式，产品主窗口和业务对象不变。WebView 可按页面策略选择隐藏保活或销毁释放。

### 3.4 独立 Web 对话框

原生程序创建一个普通顶层窗口，再将 WebView 作为其内容。窗口标题、模态关系、最小化、关闭等仍由 C++ 管理。

## 4. 总体架构

```text
┌─────────────────────────────────────────────────────────────┐
│                       C++ 产品程序                          │
│  原生窗口 / 业务对象 / 数据服务 / 文件服务 / 设备服务      │
└───────────────────────────────┬─────────────────────────────┘
                                │ Public C++ API
┌───────────────────────────────▼─────────────────────────────┐
│                  Company Hybrid UI Framework                │
│                                                             │
│  Runtime Core      WebView        Page & Resource           │
│  ────────────      ───────        ───────────────           │
│  CEF 生命周期      HWND 容器      app:// 资源协议           │
│  线程与任务        页面状态       资源包/开发服务器         │
│  Browser 管理      尺寸/DPI       MIME/CSP/版本校验         │
│                                                             │
│  Native Bridge     Security       Diagnostics               │
│  ─────────────     ────────       ───────────               │
│  Promise 调用      Origin 策略    日志/指标/Trace           │
│  Native Event      Frame 策略     Crash Dump                │
│  Schema 校验       方法权限       自检与版本信息            │
└───────────────────────────────┬─────────────────────────────┘
                                │ CEF API / IPC
┌───────────────────────────────▼─────────────────────────────┐
│        CEF Runtime + company_cef_subprocess.exe             │
│        Browser / Renderer / GPU / Network Process           │
└─────────────────────────────────────────────────────────────┘
```

## 5. 模块划分

### 5.1 Runtime Core

负责进程级能力：

- CEF 初始化和关闭；
- subprocess 路径和子进程入口；
- CEF Settings 构建；
- 消息循环模式；
- CEF 线程任务投递；
- Browser 实例注册和计数；
- 全部 Browser 关闭后的最终 Shutdown；
- 运行时目录和资源完整性检查；
- CEF、Chromium、SDK 版本查询。

约束：一个进程最多存在一个 Runtime，业务代码不能直接调用 `CefInitialize`、`CefShutdown` 或 `CefDoMessageLoopWork`。

### 5.2 WebView

WebView 是业务最常使用的对象，负责：

- 绑定父 HWND；
- 创建和持有一个 Browser 实例；
- 设置位置、尺寸、可见性和焦点；
- 处理最小化、恢复和 DPI 变化；
- 加载内部页面；
- 导航、刷新和停止加载；
- 页面加载状态和错误通知；
- 安全关闭和关闭完成通知；
- renderer 崩溃通知及恢复策略。

### 5.3 Page & Resource

负责将前端页面作为产品资源管理：

- 注册 `app://` 内部协议；
- 从目录、资源包或压缩包加载页面；
- 路径规范化和目录穿越防护；
- MIME、缓存、ETag 和 CSP Header；
- 产品、模块和资源版本；
- 开发模式映射本地开发服务器；
- 生产资源签名或 Hash 校验；
- 资源不存在、校验失败时展示统一错误页。

### 5.4 Native Bridge

负责 JS 与 C++ 的双向交互：

- JS Promise 调用 C++；
- C++ 异步 Resolve/Reject；
- C++ 向页面发送事件；
- 页面订阅和取消订阅；
- 请求 Schema 和响应 Schema；
- 请求超时、取消和页面关闭清理；
- payload 大小、并发和频率限制；
- trace id 和调用日志；
- binary attachment 扩展。

### 5.5 Security Policy

负责：

- 页面 scheme/origin 白名单；
- main frame 和 iframe 权限；
- 页面到模块/方法的授权；
- 外部跳转和 popup 策略；
- 文件、下载、剪贴板、摄像头等权限；
- 证书错误和 HTTP Auth；
- DevTools 和远程调试开关；
- 高风险原生调用的二次确认或审计。

### 5.6 Diagnostics

负责：

- SDK 日志回调和滚动日志；
- CEF 日志统一归档；
- Browser、Frame、Request、Trace 标识；
- 页面加载耗时和错误率；
- Bridge 调用次数、耗时、超时和失败率；
- renderer/GPU/network 进程崩溃记录；
- Crash Dump；
- 运行时诊断快照。

## 6. 对象模型

```text
HybridRuntime
├─ ProfileManager
│  ├─ DefaultProfile
│  ├─ ProductProfile
│  └─ IncognitoProfile
├─ WebViewManager
│  ├─ WebView #1
│  │  ├─ BrowserSession
│  │  ├─ PageContext
│  │  ├─ BridgeContext
│  │  └─ SecurityPolicy
│  └─ WebView #2
└─ RuntimeServices
   ├─ TaskDispatcher
   ├─ ResourceRegistry
   ├─ LogService
   └─ CrashService
```

### 6.1 Runtime 状态机

```text
Created -> Starting -> Running -> Stopping -> Stopped
                 └-> Failed
```

规则：

- 只有 `Running` 状态可以创建 WebView。
- `Stopping` 后拒绝新建 Browser 和新 Bridge 请求。
- 必须等待全部 Browser 进入 `Closed` 后才能调用 `CefShutdown`。
- Shutdown 完成后不得重新使用旧对象。

### 6.2 WebView 状态机

```text
Created -> CreatingBrowser -> Ready -> Closing -> Closed
                            ├-> LoadFailed
                            └-> RendererCrashed -> Recovering/Closed
```

规则：

- `CreateWebView` 成功只代表创建请求被接受，`OnReady` 才代表 Browser 可用。
- `CloseAsync` 可重复调用，但只触发一次实际关闭。
- Browser 关闭后所有 pending Bridge 请求必须 Reject 或 Cancel。

### 6.3 PageContext

每次打开页面创建独立 PageContext，包含：

- `page_id`；
- `browser_id`；
- `frame_id`；
- 当前 URL/origin；
- 初始化参数；
- 已授权模块；
- pending request；
- event subscription；
- 页面加载和销毁状态。

页面刷新或主 frame 导航后，旧 PageContext 必须失效。

## 7. 公共 API 设计

### 7.1 ABI 策略

建议采用两层接口：

1. 底层以 opaque handle、固定宽度类型和版本化结构体形成稳定 C ABI。
2. 产品开发主要使用头文件中的 C++ RAII/PImpl 包装。

这样既能保持 C++ 使用体验，也能降低不同 Debug/Release、编译器配置和 DLL 边界带来的 ABI 风险，并为未来 C# 等语言适配留出空间。

公共接口不得暴露：

- `CefBrowser`、`CefClient` 等 CEF 类型；
- STL 容器对象跨 DLL 所有权；
- 由调用方和 SDK 混合释放的内存；
- 无版本号的可变结构体。

### 7.2 Runtime API 示例

```cpp
hybrid::RuntimeOptions runtimeOptions;
runtimeOptions.subprocessPath = L"company_cef_subprocess.exe";
runtimeOptions.cacheRoot = L"data/cef-cache";
runtimeOptions.logRoot = L"logs/cef";
runtimeOptions.messageLoopMode = hybrid::MessageLoopMode::Managed;
runtimeOptions.enableSandbox = true;

auto result = hybrid::Runtime::Start(runtimeOptions);
if (!result) {
    ReportError(result.error());
    return;
}

std::shared_ptr<hybrid::Runtime> runtime = result.value();
```

### 7.3 WebView API 示例

```cpp
hybrid::WebViewOptions viewOptions;
viewOptions.parentWindow = parentHwnd;
viewOptions.bounds = {0, 0, width, height};
viewOptions.profile = runtime->Profiles().Default();
viewOptions.pagePolicy = settingsPagePolicy;

auto webview = runtime->CreateWebView(viewOptions);

webview->Events().OnReady([] {
    // Browser 和主 frame 已就绪。
});

webview->Events().OnLoadFailed([](const hybrid::LoadError& error) {
    ShowProductError(error.message);
});

webview->OpenPage(hybrid::PageRequest{
    .url = "app://product/settings/index.html",
    .initialData = BuildSettingsContext()
});
```

### 7.4 布局和显示

```cpp
webview->SetBounds({0, toolbarHeight, width, height - toolbarHeight});
webview->SetVisible(true);
webview->SetFocus();

// 切回原生页面时可以选择隐藏保活。
webview->SetVisible(false);

// 或释放页面和 Browser。
webview->CloseAsync();
```

### 7.5 HybridContentHost

框架可提供一个可选的内容宿主，统一处理原生/Web 切换：

```cpp
contentHost.ShowNative(nativePanel);

contentHost.ShowWeb({
    .page = "app://product/report/index.html",
    .keepAliveWhenHidden = true,
    .initialData = reportContext
});
```

该组件只管理内容显示，产品窗口的标题、菜单、模态关系和关闭逻辑仍属于 C++。

## 8. 线程与消息循环

### 8.1 线程角色

```text
产品 UI 线程
├─ 原生 HWND 操作
├─ 产品 UI 回调
└─ WebView 布局/显示请求

CEF UI 线程
├─ Browser 生命周期
├─ CEF Client 回调
└─ renderer IPC

Framework Worker Pool
├─ Native Bridge 业务 handler
├─ Schema 校验
└─ 非 UI 耗时操作
```

### 8.2 消息循环模式

框架支持两种模式：

| 模式 | 适用场景 | 要求 |
|---|---|---|
| Managed | 默认 Win32/MFC 产品 | 框架管理 CEF 消息调度，产品不调用 `ce_sdk_do_work` |
| HostIntegrated | Qt 或有特殊消息循环的宿主 | 通过宿主 Dispatcher 和 CEF 调度回调集成，不使用固定 10ms Timer |

产品 API 不应暴露 `CefDoMessageLoopWork`。固定 Timer 只能作为临时兼容方式，不作为 V2 正式设计。

### 8.3 回调线程

- 所有 CEF 回调先进入框架内部。
- 产品事件默认通过 `IAppDispatcher` 投递回产品 UI 线程。
- Bridge handler 默认在线程池运行。
- 明确需要操作原生 UI 的 handler，必须显式切换到产品 UI Dispatcher。
- Debug 版本对错误线程调用进行断言和日志提示。

## 9. 窗口承载与尺寸管理

当前采用 windowed HWND 子窗口模式时，框架应：

1. 使用 `SetAsChild(parentHwnd, initialRect)` 创建 Browser。
2. 在 `OnAfterCreated` 保存实际 CEF 子 HWND。
3. 宿主尺寸变化时通过 `SetWindowPos` 或 `MoveWindow` 调整子 HWND。
4. 最小化时停止无意义布局，恢复后重新应用最后尺寸。
5. 处理 `WM_DPICHANGED`，更新页面缩放和窗口像素尺寸。
6. 隐藏页面时调用 HWND 显示控制，并按策略决定是否暂停渲染。
7. WebView 销毁时等待 `OnBeforeClose`，不得直接 `CefShutdown`。

后续如产品需要透明页面、截图、无 HWND 合成，再单独实现 OSR WebView，不与第一阶段混合。

## 10. 页面与资源体系

### 10.1 生产协议

生产页面使用内部协议：

```text
app://product/settings/index.html
app://product/report/index.html
app://shared/components/index.js
```

需要在 CEF 初始化前注册 scheme，并由统一 ResourceHandler 提供资源。

### 10.2 资源来源

ResourceProvider 支持：

- 安装目录下的版本化资源目录；
- 单文件资源包；
- 产品 EXE/DLL resource；
- 开发模式下的本地目录；
- 开发模式下的 localhost 前端服务器。

生产环境默认禁止回退到开发服务器。

### 10.3 资源安全

- 对请求路径做 canonicalize；
- 拒绝 `..`、绝对路径和越权模块访问；
- 返回正确 MIME；
- 默认 CSP 禁止任意远程 script；
- 资源包提供版本、Hash 或签名清单；
- 校验失败时停止加载，不静默使用旧文件；
- 外部链接由 C++ 策略决定是否交给系统浏览器。

### 10.4 页面初始化数据

不通过拼接 JavaScript 传递初始化参数。页面在 Bridge ready 后读取一次性 PageContext：

```javascript
const context = await window.companyNative.getPageContext();
```

PageContext 由 C++ 创建，带页面权限和业务参数，但不得包含长期密钥。

## 11. Native Bridge 设计

### 11.1 传输层

优先基于 CEF 官方 `CefMessageRouterBrowserSide` 和 `CefMessageRouterRendererSide` 构建请求通道，减少自行管理 IPC、回调和 context 销毁的错误。

页面只暴露一个稳定入口：

```javascript
window.companyNative.invoke(module, method, payload, options)
```

上层可以生成类型友好的 JavaScript/TypeScript SDK，但不为每个 C++ 方法动态拼接一段 V8 extension 代码。

### 11.2 Promise 调用

```javascript
try {
  const result = await window.companyNative.invoke(
    "settings",
    "save",
    { theme: "dark", autoStart: true },
    { timeout: 10000 }
  );
} catch (error) {
  showError(error.code, error.message);
}
```

### 11.3 C++ 模块注册

```cpp
class SettingsBridgeModule final : public hybrid::BridgeModule {
public:
    std::string_view Name() const override { return "settings"; }

    void Register(hybrid::MethodRegistry& methods) override {
        methods.RegisterAsync(
            "save",
            SaveSettingsRequestSchema(),
            SaveSettingsResponseSchema(),
            [this](hybrid::BridgeRequest request,
                   hybrid::BridgeCompletion completion) {
                settingsService_.SaveAsync(
                    request.Json(),
                    [completion](auto result) mutable {
                        if (result) {
                            completion.Resolve(result.value());
                        } else {
                            completion.Reject(result.error());
                        }
                    });
            });
    }
};
```

### 11.4 请求协议

内部请求至少包含：

```json
{
  "protocolVersion": 2,
  "requestId": "uuid",
  "browserId": 12,
  "frameId": "main-frame-id",
  "pageId": "settings",
  "origin": "app://product",
  "module": "settings",
  "method": "save",
  "payload": {},
  "deadlineMs": 10000,
  "traceId": "trace-id"
}
```

`browserId`、`frameId` 和 `origin` 以 CEF 回调实际信息为准，不能信任页面自行填写的数据。

### 11.5 参数类型

基础通道使用 JSON，正式支持：

- null；
- bool；
- int64；
- double；
- UTF-8 string；
- object；
- array；
- optional/default；
- enum、范围和长度约束。

二进制数据不进行 Base64 大对象滥传，应设计 attachment：小对象使用 `CefBinaryValue`，大对象使用临时文件或共享内存句柄，并设置生命周期和大小限制。

### 11.6 C++ 向页面发送事件

C++ 不再拼接 `ExecuteJavaScript("xxx(...)")`：

```cpp
webview->Events().Emit("project.changed", payload);
```

前端：

```javascript
const unsubscribe = window.companyNative.on(
  "project.changed",
  payload => refreshProject(payload)
);
```

页面卸载时自动取消全部订阅。

### 11.7 超时、取消与限流

- 每个方法有默认 timeout；
- 页面可在许可范围内缩短 timeout，不能无限延长；
- 页面关闭、刷新、frame 销毁时取消 pending 请求；
- WebView 关闭时拒绝所有未完成请求；
- 每个页面和方法配置并发上限；
- payload 和 response 设置字节上限；
- 超限返回结构化错误，不允许导致 Browser 进程内存无界增长。

## 12. 安全模型

### 12.1 默认拒绝

未配置 PagePolicy 的页面：

- 不获得 Native Bridge；
- 不允许访问本地资源；
- 不允许 popup；
- 不允许高风险权限；
- 外部导航交由 C++ 决策。

### 12.2 页面策略

```cpp
hybrid::PagePolicy settingsPolicy;
settingsPolicy.allowedOrigins = {"app://product"};
settingsPolicy.allowedModules = {
    {"settings", {"read", "save"}},
    {"account", {"getCurrentUser"}},
    {"window", {"closePage"}}
};
settingsPolicy.mainFrameOnly = true;
settingsPolicy.allowPopup = false;
settingsPolicy.allowExternalNavigation = false;
settingsPolicy.enableDevTools = IsDebugBuild();
```

### 12.3 双侧校验

renderer 侧控制对象是否注入，browser 侧再次检查：

- Browser 是否仍存在；
- Frame 是否仍有效；
- 是否 main frame；
- 当前实际 URL/origin；
- 页面策略是否允许模块和方法；
- 请求是否超时、超限或已取消。

不能只依赖前端 JavaScript 校验。

### 12.4 外部页面

如果 WebView 需要打开公司站点或互联网页面：

- 默认不注入原生 Bridge；
- 与内部页面使用不同 Profile；
- 禁止从外部页面跳转到高权限内部 PageContext；
- 外部链接优先交给系统浏览器；
- 必须经过明确的产品安全评审才能开放任何原生模块。

### 12.5 Sandbox

V2 应将 Windows CEF Sandbox 纳入正式构建和发布。若个别产品无法启用，必须由产品显式配置并记录风险，不能作为全框架硬编码默认值。

## 13. 产品基础能力范围

### 13.1 Core 必须实现

| 领域 | 必须能力 |
|---|---|
| Runtime | 初始化、子进程、消息调度、安全关闭、版本查询 |
| WebView | 多实例、HWND 嵌入、布局、显示/隐藏、焦点、DPI |
| Page | app://、页面打开、刷新、加载状态、错误页 |
| Bridge | Promise、异步 handler、event、Schema、超时、取消 |
| Security | origin/frame/method 权限、外链和 popup 策略 |
| Stability | renderer crash、关闭状态机、资源上限 |
| Diagnostics | 日志、错误码、trace、运行时自检 |
| Packaging | SDK、subprocess、CEF 运行时、资源、PDB、许可证 |

### 13.2 标准组件建议实现

| 组件 | 典型用途 |
|---|---|
| FileDialogService | 页面请求原生打开/保存对话框 |
| ClipboardService | 受控剪贴板访问 |
| DownloadService | 下载路径、进度、取消、审计 |
| PrintService | 打印和 PDF |
| Cookie/ProfileService | 登录态和产品隔离 |
| DevToolsService | Debug 环境诊断 |
| ExternalLinkService | 使用系统浏览器打开外链 |
| WindowService | 关闭页面、标题、最小化等受控窗口操作 |

### 13.3 按需扩展

- 网络请求拦截；
- 自定义代理；
- OSR/透明渲染；
- 截图；
- 摄像头、麦克风等媒体权限；
- WebRTC；
- 自动化页面测试接口。

## 14. 错误体系

### 14.1 C++ 错误码

```text
HYBRID_OK
HYBRID_E_INVALID_ARGUMENT
HYBRID_E_INVALID_STATE
HYBRID_E_RUNTIME_NOT_READY
HYBRID_E_BROWSER_CLOSED
HYBRID_E_PAGE_NOT_ALLOWED
HYBRID_E_BRIDGE_METHOD_NOT_FOUND
HYBRID_E_SCHEMA_VALIDATION
HYBRID_E_PERMISSION_DENIED
HYBRID_E_TIMEOUT
HYBRID_E_CANCELLED
HYBRID_E_PAYLOAD_TOO_LARGE
HYBRID_E_CEF_FAILURE
```

### 14.2 Bridge 错误

```json
{
  "code": "SCHEMA_VALIDATION",
  "message": "Field 'theme' must be a string",
  "requestId": "...",
  "traceId": "...",
  "details": {
    "field": "theme"
  }
}
```

生产环境的错误不能泄漏本地路径、堆栈、密钥和内部 SQL；详细信息写入本地受控日志并通过 trace id 关联。

## 15. 配置设计

配置分为三层：

1. Runtime 配置：进程启动后不可变。
2. Profile 配置：Cookie、缓存、代理和登录态隔离。
3. PagePolicy：每个页面的权限。

示例：

```json
{
  "runtime": {
    "cacheRoot": "data/cef-cache",
    "logRoot": "logs/cef",
    "logLevel": "info",
    "enableSandbox": true
  },
  "development": {
    "enableDevTools": false,
    "allowLocalhostFrontend": false
  },
  "limits": {
    "maxBridgePayloadBytes": 1048576,
    "maxConcurrentBridgeRequestsPerPage": 32,
    "defaultBridgeTimeoutMs": 30000
  }
}
```

安全策略不能只依赖容易被替换的外部 JSON，应支持代码内默认策略、配置签名或由产品安全模块提供。

## 16. 日志与可观测性

统一日志字段：

```text
timestamp
level
productVersion
sdkVersion
cefVersion
processType
processId
browserId
frameId
pageId
requestId
traceId
event
durationMs
errorCode
```

必须记录：

- Runtime 启停；
- Browser 创建和关闭；
- 主页面加载成功/失败；
- 被拒绝的导航、popup 和 Bridge 调用；
- Bridge 超时、异常和慢调用；
- renderer/GPU/network crash；
- 资源校验失败；
- CEF 运行时缺失或版本不匹配。

Debug 环境可输出 payload 摘要，生产环境默认脱敏。

## 17. 目录与代码组织

```text
cef-framework/
├─ api/
│  ├─ c/                         稳定 C ABI
│  └─ cpp/                       C++ RAII/PImpl API
├─ core/
│  ├─ runtime/
│  ├─ browser/
│  ├─ profile/
│  ├─ threading/
│  └─ errors/
├─ bridge/
│  ├─ protocol/
│  ├─ browser/
│  ├─ renderer/
│  ├─ schema/
│  └─ events/
├─ resource/
│  ├─ scheme/
│  ├─ providers/
│  └─ package/
├─ security/
├─ diagnostics/
├─ platform/
│  └─ windows/
├─ adapters/
│  ├─ win32/
│  ├─ mfc/
│  └─ qt/
├─ subprocess/
├─ components/
│  ├─ file_dialog/
│  ├─ download/
│  ├─ print/
│  └─ devtools/
├─ tests/
│  ├─ unit/
│  ├─ integration/
│  ├─ security/
│  ├─ abi/
│  └─ performance/
├─ test_host/
├─ examples/
└─ packaging/
```

Demo 和示例只展示用法，不能代替测试。

## 18. 构建与交付

### 18.1 交付内容

```text
cef-framework-package/
├─ include/
├─ lib/
├─ bin/
│  ├─ hybrid_ui.dll
│  ├─ company_cef_subprocess.exe
│  ├─ libcef.dll
│  ├─ chrome_elf.dll
│  ├─ 其他 CEF 运行时
│  └─ locales/
├─ debug/
├─ symbols/
├─ licenses/
├─ cmake/
└─ manifest.json
```

`manifest.json` 记录 SDK、CEF、Chromium、运行时文件 Hash 和构建信息。

### 18.2 下游接入

继续保留当前较好的 CMake 消费方式：

```cmake
find_package(hybrid_ui CONFIG REQUIRED)
target_link_libraries(product PRIVATE hybrid_ui::hybrid_ui)
hybrid_ui_deploy_runtime(product)
```

部署函数应验证配置、架构和 CEF 版本匹配，不只复制目录。

### 18.3 版本策略

- SDK 使用语义版本；
- 公共 C ABI 单独维护 `api_version`；
- CEF 版本记录在 manifest；
- 支持查询编译版本与运行时版本；
- 发现 DLL 和资源版本不一致时拒绝启动并给出明确诊断。

## 19. 测试体系

### 19.1 单元测试

- Runtime/WebView 状态机；
- Bridge 协议编码解码；
- Schema 校验；
- PagePolicy；
- URL/origin 解析；
- 资源路径规范化；
- 错误映射；
- 请求超时和取消；
- payload 限制。

### 19.2 集成测试

- CEF Runtime 启停；
- 创建、显示、缩放、隐藏和关闭 WebView；
- 同时创建多个 WebView；
- 页面加载成功和失败；
- JS 调 C++ 成功、Reject、超时和取消；
- C++ 事件推送页面；
- 页面刷新时清理 pending 请求；
- renderer 进程被终止后的事件和恢复；
- 程序退出无残留子进程。

### 19.3 安全测试

- 未授权 origin 调用 Bridge；
- iframe 调用高权限方法；
- 导航后复用旧 PageContext；
- 方法名和参数注入；
- 超大 payload；
- 高频调用和并发耗尽；
- 目录穿越；
- 被篡改的资源包；
- 外部页面跳转内部页面；
- 生产环境开启 DevTools 的错误配置。

### 19.4 稳定性和性能测试

- Browser 创建/关闭循环不少于 1000 次；
- Runtime 启停循环；
- 多 WebView 长时间运行；
- 页面频繁切换；
- 启动耗时、首屏耗时；
- 单 WebView 和多 WebView 内存基线；
- Bridge P50/P95/P99 延迟；
- renderer crash 恢复时间。

### 19.5 ABI 与包测试

- Debug/Release 消费；
- 公共 C/C++ 头独立编译；
- 旧版本产品加载新版本兼容包；
- 运行时缺文件和版本错配；
- CMake 安装包消费；
- symbols、licenses 和 manifest 完整性。

## 20. 从当前 cef-sdk 迁移

### 20.1 总体策略

不建议直接把当前 V1 修改成 V2。应新建 V2 内核，保留 V1 作为兼容层，避免在修复生命周期的同时继续扩展旧的全局模型。

```text
现有产品/Demo
    │ ce_sdk_* 兼容 API
    ▼
V1 Compatibility Adapter
    │
    ▼
V2 Runtime / WebView / Bridge
```

### 20.2 可保留内容

- CMake package 和 runtime 自动部署思路；
- 公共头与 CEF 私有头隔离；
- Debug/Release 独立包；
- JSON 作为基础业务数据格式；
- JS/C++ 使用 request id 关联调用；
- 类式业务模块组织思路。

### 20.3 应替换内容

- `g_browser/g_client/g_app` 全局对象；
- 单 Browser API；
- 固定 10ms 消息泵；
- 错误的 `WasResized` 调用；
- 立即 `CloseBrowser + CefShutdown`；
- 通过子进程命令行传方法 Schema；
- 动态生成大量 namespace/method JavaScript；
- callback-only Bridge；
- 无 origin/frame 权限的全局注入；
- 一次性且失败不可重试的配置加载；
- 类型声明和实现不一致的注册宏。

### 20.4 兼容策略

- `ce_sdk_init` 适配到 `Runtime::Start`；
- `ce_sdk_create_browser` 创建默认 WebView；
- `ce_sdk_execute_js` 暂时适配到 `EvaluateJavaScript` 的 fire-and-forget 模式；
- 旧 handler 转换成新 BridgeModule；
- 对旧 API 标注 deprecated；
- 新产品不得再使用 V1 API；
- 至少完成一个正式产品试点后再移除兼容层。

## 21. 分阶段实施方案

### 阶段 0：需求冻结与接口评审

交付物：

- 使用场景清单；
- Core/可选能力边界；
- 线程模型；
- 安全威胁模型；
- C/C++ 公共 API 草案；
- Bridge 协议草案；
- CEF 版本选择和升级策略。

验收：至少由框架、两个产品、前端和安全负责人共同评审通过。

### 阶段 1：Runtime + WebView 内核

实现：

- Runtime 状态机；
- 独立 subprocess；
- 多 WebView；
- HWND 嵌入；
- 正确缩放/DPI；
- 页面状态；
- 正确关闭；
- CMake 包和运行时 manifest。

验收：多窗口、反复创建关闭、进程退出和尺寸测试通过。

### 阶段 2：Page Resource + 安全 Bridge

实现：

- `app://`；
- 资源包；
- PageContext；
- Promise Bridge；
- 异步 handler；
- Native Event；
- Schema；
- origin/frame/method 权限；
- timeout/cancel/limit。

验收：功能、异常、安全和页面销毁测试全部通过。

### 阶段 3：标准产品组件

根据试点产品优先实现：

- File Dialog；
- 外链处理；
- Cookie/Profile；
- 下载；
- 打印/PDF；
- DevTools；
- renderer crash 恢复。

### 阶段 4：工程化与试点

实现：

- 日志、指标、Trace；
- Crash Dump；
- CI；
- 性能基线；
- 安全测试；
- V1 兼容层；
- 正式产品试点。

### 阶段 5：推广和持续升级

- 输出开发手册、API 文档和示例；
- 建立版本发布和回滚机制；
- 建立 CEF 安全升级周期；
- 收敛各产品自行实现的 WebView/Bridge；
- 逐步停止 V1 接口维护。

## 22. 第一版正式交付验收标准

第一版可以进入公司产品使用，至少满足：

1. 一个进程可稳定创建多个 WebView。
2. WebView 可嵌入、移动、缩放、隐藏、恢复和关闭。
3. 连续创建关闭 1000 次无崩溃和残留 CEF 子进程。
4. Runtime 只在最后一个 Browser 关闭后执行 Shutdown。
5. 页面通过 `app://` 加载，生产包资源可校验。
6. JS 调 C++ 使用 Promise，支持异步、错误、超时和取消。
7. C++ 可向页面发送结构化事件。
8. 页面刷新、跳转和关闭后不存在悬空 callback。
9. 未授权 origin、iframe 和方法无法调用原生能力。
10. Bridge 参数在 C++ 侧强制校验。
11. Debug/Release SDK 包均可由独立产品工程消费。
12. 日志能够通过 browser id、request id、trace id 还原问题链路。
13. renderer crash、资源缺失、CEF 版本错配有明确错误和恢复/退出行为。
14. 核心单元测试、集成测试、安全测试进入 CI。
15. 至少一个正式产品完成试点并通过长时间稳定性验证。

## 23. 方案结论

本次重构的核心不是增加更多浏览器按钮或把 CEF 全部 API 暴露出去，而是建立一个清晰、稳定的混合 UI 边界：

```text
C++ 产品拥有窗口、业务和生命周期
             │
             ▼
Hybrid UI Framework 提供受控 WebView
             │
             ▼
前端页面负责界面和交互，通过安全 Bridge 使用 C++ 服务
```

最终业务开发人员只需要理解 WebView、Page、BridgeModule 和事件，不需要理解 CEF 多进程、V8、IPC、线程、关闭时序和运行时部署。CEF 升级、安全策略和稳定性问题由框架统一承担，从而真正形成可供公司多个 C++ 产品复用的完整 Web UI 基础能力。
