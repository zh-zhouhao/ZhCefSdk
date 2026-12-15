# cef-sdk 能力盘点、完整性评估与缺口分析

> 评估日期：2026-10-24  
> 评估对象：当前 `cef-sdk` 源码、公共头文件、CMake 包、安装包消费测试，以及相邻 `demo` 中的两个示例工程。  
> CEF 基线：`120.1.10+g3ce3184 / Chromium 120.0.6099.129 / Windows x64`。

## 1. 结论先行

当前工程的准确定位是：**Windows x64 / Win32 单窗口场景下，封装了 CEF 初始化、子窗口浏览器创建、手动消息泵、JS ↔ C++ 回调桥及 CMake 打包的轻量 SDK**。

它已经打通以下最小闭环：

```text
Win32 宿主启动
  -> CEF browser/renderer 多进程初始化
  -> 创建一个内嵌浏览器
  -> 页面 JS 调用 C++ handler
  -> C++ 返回 JSON 到 JS callback
  -> C++ 也可向主 frame 单向执行 JavaScript
```

但“功能是否完全”需要分目标回答：

| 目标 | 结论 | 说明 |
|---|---|---|
| 运行现有两个 Demo | 基本具备 | 类式 JSAPI、多级命名空间、双向调用示例、Debug/Release 打包均可编译 |
| 作为内部受控页面的最小原型 SDK | 部分具备 | 主流程已有，但关闭时序、窗口缩放、错误回传等问题应先修复 |
| 作为通用 CEF 封装 | 不完整 | 只覆盖 CEF 很小的一部分，缺少浏览器控制、事件、网络、下载、Cookie、多实例等常用能力 |
| 作为可加载公网/不受信页面的生产 SDK | 当前不建议 | JSBridge 没有来源白名单、frame 隔离、权限控制；同时固定关闭沙箱，CEF/Chromium 基线也较旧 |

**总体判断：构建交付能力相对完整，最小 JSBridge 闭环已形成；浏览器产品能力、生命周期稳健性、安全边界和自动化测试明显不完整。**

## 2. 本次盘点依据与验证结果

### 2.1 检查范围

- 公共接口：`include/cef_sdk/cef_sdk.h`、`include/cef_sdk/jsapi.h`。
- 核心实现：`src/cef_sdk.cpp`、`src/sdkapp.cpp`、`src/sdk_client.h`、`src/sdk_ipc.cpp`、`src/v8_handler.h`、`src/util/util.cpp`。
- 构建交付：`CMakeLists.txt`、`CMakePresets.json`、`cmake/`。
- 测试：`tests/package_consumer/`。
- 使用样例：`../demo/001_jsapi_demo`、`../demo/002_bidirectional_demo`。

### 2.2 实际验证

本次执行并通过：

- `cef-sdk` Debug、Release 编译及 `package-all` 安装打包。
- 安装包消费工程 `tests/package_consumer` 的 Debug、Release 编译与运行时文件部署。
- 两个 Demo 的 Debug、Release 编译和安装打包。

本次没有进行人工 GUI 点击、异常注入、恶意页面或长时间稳定性测试。因此，本文中的运行时风险来自源码审查和 CEF API 语义核对，不能等同于完整运行验收。

现有测试的覆盖范围仅为“公共头可编译、导入库可链接、运行时可复制”。工程没有 CTest 用例，也没有 JSBridge、浏览器生命周期或安全边界的自动化运行测试。

## 3. 当前能力结构

```text
cef-sdk
├─ 进程与生命周期
│  ├─ browser/renderer 等子进程分流
│  ├─ CefInitialize
│  ├─ 外部消息泵 CefDoMessageLoopWork
│  └─ CefShutdown
├─ 浏览器承载
│  ├─ Win32 HWND 子窗口
│  ├─ 单个全局 browser/client
│  ├─ 初始 URL 加载
│  └─ 主 frame 执行 JavaScript
├─ JSBridge
│  ├─ V8 extension 注入
│  ├─ renderer -> browser IPC
│  ├─ C++ handler 同步执行
│  ├─ browser -> renderer IPC 回包
│  └─ JS callback 解析结果
├─ JSAPI 描述层
│  ├─ 默认/自定义命名空间
│  ├─ 配置文件映射类到命名空间
│  ├─ CRTP 类式注册宏
│  ├─ 三级/四级子节点
│  └─ 参数、返回值、异常包装
└─ 构建与交付
   ├─ Windows x64 / MSVC / C++17
   ├─ Debug、Release DLL/PDB
   ├─ CMake find_package 包
   ├─ CEF 运行时和资源部署
   └─ 旧 include 路径兼容
```

## 4. 已封装能力明细

状态说明：

- **已支持**：存在实现，主流程可使用。
- **部分支持**：存在接口或基本实现，但能力、契约或稳健性不完整。
- **未支持**：没有公共接口或实现。
- **存在缺陷**：公开行为和代码实现不一致，或当前实现方法不符合 CEF 使用语义。

### 4.1 公共 API 一览

| API | 当前用途 | 主要限制 |
|---|---|---|
| `ce_sdk_init` | CEF 子进程分流并初始化 browser 进程 | 固定配置较多；错误码与子进程退出码未分型 |
| `ce_sdk_create_browser` | 在一个 HWND 中异步创建子浏览器 | 无实例 handle、无创建完成回调、只适合单实例 |
| `ce_sdk_on_size` | 接收宿主窗口尺寸变化 | 当前实现对 windowed 浏览器无效，见 P0-3 |
| `ce_sdk_do_work` | 驱动外部 CEF 消息泵 | 调用频率完全由宿主保证 |
| `ce_sdk_execute_js` | 在当前全局 browser 的主 frame 执行 JS | 单向、无返回值、无异常、无 frame 选择 |
| `ce_sdk_shutdown` | 请求关闭 browser 并关闭 CEF | 当前未等待异步关闭完成，见 P0-2 |
| `ce_sdk_register_handler` | 向默认 `native` 节点注册低层 handler | 无参数签名；直接方法无法接收 callback 结果 |
| `ce_sdk_register_ns_handler` | 向指定节点注册低层 handler | `ns=null/empty` 的文档与实现不一致 |
| `ce_sdk_create_namespace` | 创建一个即使没有方法也可注入的节点 | 必须在 renderer 创建前完成 |
| `ce_sdk_load_config` | 从 JSON 把 C++ 类绑定到前端节点 | 只执行一次、失败不可重试、错误不可诊断 |

此外，`jsapi.h` 还导出了 `ce_sdk_register_method`、`ce_sdk_register_module`、`ce_sdk_register_submodule`。它们服务于头文件中的模板和宏，应视为内部支撑符号，而不是稳定的业务层 API。

### 4.2 CEF 初始化与进程模型

| 能力 | 状态 | 当前实现与边界 |
|---|---|---|
| CEF 子进程分流 | 已支持 | `ce_sdk_init()` 内部调用 `CefExecuteProcess`，子进程返回退出码 |
| browser 主进程初始化 | 已支持 | 调用 `CefInitialize`；固定使用外部消息泵 |
| 手动消息循环 | 已支持 | 宿主周期调用 `ce_sdk_do_work()`，Demo 使用 10ms Win32 Timer |
| 缓存与日志 | 部分支持 | 固定写到 EXE 目录下 `ce_sdk_cache`、`cef.log`，不可配置 |
| CEF Settings 配置 | 未支持 | 用户不能配置语言、User-Agent、代理、缓存目录、远程调试端口、子进程路径等 |
| GPU 策略 | 部分支持 | 固定追加 `disable-gpu` 和 `disable-gpu-compositing`，没有开关 |
| Sandbox | 未支持/有风险 | `settings.no_sandbox = true` 固定关闭沙箱 |
| 初始化状态与错误详情 | 未支持 | 只有整数返回值；主进程初始化失败也返回正数 `1`，和“子进程退出码”语义混在一起 |
| 重复初始化/重复关闭保护 | 未支持 | 没有显式状态机和幂等保护 |

### 4.3 浏览器窗口与页面能力

| 能力 | 状态 | 当前实现与边界 |
|---|---|---|
| 在 HWND 中创建浏览器 | 已支持 | `CefWindowInfo::SetAsChild`，windowed 模式 |
| 初始 URL | 已支持 | 接口接受字符串，Demo 验证了本地 `file://` 页面；注释声明可传 http/https/file/data |
| 创建完成通知 | 未支持 | `CreateBrowser` 是异步创建，外部只能拿到“是否接受创建请求”，没有 ready/error 回调 |
| 单浏览器 | 已支持 | 使用全局 `g_browser`、`g_client` 保存唯一实例 |
| 多浏览器/多窗口 | 未支持 | 第二个浏览器会覆盖全局对象，接口也没有 browser handle |
| 窗口缩放 | 存在缺陷 | `ce_sdk_on_size(width,height)` 丢弃宽高并调用 `WasResized()`；CEF 120 头文件明确说明该方法只用于 windowless rendering，而当前 SDK 使用的是 HWND 子窗口模式 |
| C++ 执行 JS | 部分支持 | `ce_sdk_execute_js()` 只在主 frame 单向执行，无返回值、完成回调、异常信息或 frame 选择 |
| 导航控制 | 未支持 | 无 LoadURL、Back、Forward、Reload、StopLoad、CanGoBack/Forward |
| 页面状态/事件 | 未支持 | 无加载开始/完成/失败、地址变化、标题变化、焦点、崩溃、控制台消息等回调 |
| 弹窗与新窗口 | 未支持 | 无 popup 拦截、新窗口策略或多窗口管理 |
| 窗口外渲染 OSR | 未支持 | 没有 CefRenderHandler、透明背景、离屏画面回调 |

### 4.4 JS -> C++ 桥

| 能力 | 状态 | 当前实现与边界 |
|---|---|---|
| V8 全局对象注入 | 已支持 | renderer 初始化时注册 V8 extension，生成 `window.<namespace>` 对象 |
| 命名空间 | 已支持 | 支持默认 `native`、自定义二级节点，以及点分隔的多级路径 |
| 动态调用 | 已支持 | 每个节点提供 `invoke(method, ...args, callback?)` |
| 类式注册 | 已支持 | `ce_sdk_module<T>` + `CE_SDK_MODULE` + `CE_JS_REGISTER_FUNC` |
| 多级对象 | 已支持 | `CE_JS_REGISTER_OBJ` 可声明三级、四级及更深节点 |
| 配置映射 | 部分支持 | `jsapi.config.json` 把 EXE 基础名下的 C++ 类绑定到一个或多个 namespace |
| renderer -> browser IPC | 已支持 | 通过 `CefProcessMessage` 传 request id、namespace、method、JSON 参数 |
| C++ handler 调用 | 已支持 | browser 进程 UI 线程同步执行 handler，支持 `user_data` 的低层注册入口 |
| browser -> renderer 回包 | 已支持 | 通过 request id 找 JS callback，JSON.parse 后回调 |
| Promise API | 未支持 | 只有 callback 风格，没有 Promise/Future、取消、超时 |
| 异步 C++ handler | 未支持 | handler 必须同步返回；耗时任务会阻塞 browser UI 线程 |
| 调用超时/取消 | 未支持 | JS `_callbacks` 没有超时、取消和页面销毁清理通知 |
| iframe 调用 | 存在限制 | V8 handler 总是使用 `browser->GetMainFrame()` 发消息，非主 frame 中保存的 callback 不能可靠回到原上下文 |
| 来源与权限控制 | 未支持/有风险 | 未校验页面 origin、URL、frame、browser 或调用权限；只要注入对象可见，页面就能调用已注册原生方法 |

### 4.5 参数、结果与异常

| 类型/能力 | 状态 | 说明 |
|---|---|---|
| `BOOL` | 已支持 | 映射 JS boolean |
| `INT` | 已支持 | JS 侧要求整数；C++ 保存为 `long long`，当前解析部分仍按 `int` 读取整数 JSON |
| `DOUBLE` | 已支持 | 后端允许 int/double 互转 |
| `STR` | 已支持 | UTF-8 字符串经 JSON/CEF string 传输 |
| `JSON` | 已支持 | 业务侧通过 `argList.raw(i)` 获取原始对象 JSON |
| `LIST` | 已支持 | 业务侧通过 `argList.raw(i)` 获取原始数组 JSON |
| `_CALLBACK` | 已支持 | 约定在类型列表末尾，callback 不进入 C++ 参数列表 |
| `_NULL` | 部分支持 | 后端能识别 null，但自动生成的 JS 校验先把 null 判定为“缺少参数” |
| `BINARY` | 未真正支持 | 枚举和宏存在，但 JSON 通道、前端校验和后端取值均没有二进制实现 |
| 可选参数 | 未真正支持 | `ce_sdk_param_desc.optional` 与 `CE_SDK_PARAM_OPT` 存在，但 optional 信息没有进入 schema 或后端校验 |
| 缺少参数校验 | 部分支持 | 生成的直接方法会校验；`invoke()` 可绕过前端签名校验，后端对缺参会填默认值而不是报错 |
| 多余参数校验 | 未支持 | 多余参数会被忽略 |
| 标量结果 | 已支持 | null、bool、int、long long、double、string |
| 对象结果 | 已支持 | 链式 `result.object().set(...)`，嵌套对象/数组依赖 `set_raw` |
| 数组结果 | 部分支持 | 没有数组 builder，需手写 JSON 并调用 `set_raw` |
| 结果 JSON 合法性 | 未保证 | `set_raw` 不校验；NaN/Infinity、未转义对象 key 等也可能形成非法 JSON |
| 结果长度限制 | 未实现 | 公共头声明 `CE_SDK_MAX_RESULT=16384`，实现中没有使用，实际没有该上限保护 |
| handler 异常 | 部分支持 | 捕获所有 C++ 异常并返回统一错误，但不保留异常详情 |
| 业务错误回传 | 存在缺陷 | `sdk_ipc.cpp` 的错误 JSON lambda 按值捕获尚未写入的 `exc`，多数错误最终会变成 `{"error":""}` |

### 4.6 注册方式与配置

当前真正被 Demo 使用并能形成完整签名表的是类式注册：

```text
CE_SDK_MODULE
  + CE_JS_REGISTER_FUNC
  + CE_JS_REGISTER_OBJ（可选）
  + jsapi.config.json
```

实际配置格式是：

```json
{
  "exe基础名": {
    "C++类名": "前端命名空间",
    "另一个C++类名": ["命名空间1", "命名空间2"]
  }
}
```

例如 Demo 使用：

```json
{
  "001_jsapi_demo": {
    "TextModule": "text",
    "MathModule": "math",
    "TaskModule": "task"
  }
}
```

这里有几项需要澄清或修复：

1. 公共头注释写的是“二级节点 -> 类名”，实际代码与 Demo 是“类名 -> 二级节点”，文档契约相反。
2. 注释称支持按“dll/exe 名”映射，但 `getModuleBaseNameA()` 使用 `GetModuleHandle(nullptr)`，实际取的是 EXE 名，不是注册类所在 DLL 名。
3. `ce_sdk_load_config()` 使用 `std::call_once`。第一次缺文件、JSON 错误或映射缺失后，后续即使修正路径也不能重试；也不能热加载。
4. `ce_sdk_create_browser()` 自动调用配置加载但忽略返回值，因此配置失败不会阻止浏览器创建，也没有清晰诊断返回给调用方。
5. 一个 child class 在全局关系表中只能记录一个 parent，不能安全复用到多个父节点；递归绑定也没有环检测。

低层/兼容注册接口的现状：

| 接口或宏 | 结论 |
|---|---|
| `ce_sdk_register_method` | 能注册类型签名，但在 `jsapi.h` 中标为内部入口，且仍作为 DLL 符号导出 |
| `ce_sdk_register_handler` | 只能形成无类型签名；直接生成的方法没有 callback 参数，返回值会被丢弃，实用性有限 |
| `ce_sdk_register_ns_handler` | 头文件声明 `ns` 为空时使用 `native`，实现却直接返回 `-1` |
| `CE_SDK_REGISTER` | 只生成 `method_register()` 函数，没有静态对象或其他代码调用它；编译通过不代表运行时会注册 |
| `CE_SDK_METHOD` | 宏向 `ce_sdk_method_registrar` 传入的参数数量/类型与构造函数不匹配，实际展开使用时无法正常编译 |
| `CE_SDK_PARAM_OPT` | 可声明但 optional 标记在注册时被丢弃 |

### 4.7 构建、打包与下游接入

| 能力 | 状态 | 当前实现与边界 |
|---|---|---|
| DLL 构建 | 已支持 | `cef_sdk.dll` + import lib + PDB |
| Debug/Release | 已支持 | `/MDd`、`/MD` 分配置；Release 保留 PDB |
| CMake Preset | 已支持 | 配置、Debug、Release、安装和组合 workflow |
| CMake Package | 已支持 | `find_package(cef_sdk CONFIG REQUIRED)`、`cef_sdk::cef_sdk` |
| 运行时部署 | 已支持 | `cef_sdk_deploy_runtime(target)` 复制 SDK、CEF DLL、pak/dat/bin 和 locales |
| vcpkg 风格目录 | 已支持 | Release 在根 `bin/lib`，Debug 在 `debug/bin/lib` |
| 公共头隔离 | 已支持 | 下游无需引用 SDK 私有源码和 CEF 头 |
| 兼容 include | 已支持 | 同时提供 `<cef_sdk/cef_sdk.h>` 与旧 `<cef_sdk.h>` |
| ABI 风险缓解 | 部分支持 | 自定义 `ce_sdk_string` 避免直接跨 DLL 传 `std::string`；仍要求编译器、CRT、配置匹配 |
| 纯 C 调用 | 未支持 | 虽使用 `extern "C"` 导出符号，但参数类型和公共头依赖 C++ namespace、类、模板及 C++17 |
| 平台 | 仅 Windows x64 | CMake 明确拒绝非 Windows、非 MSVC、非 x64 |
| SDK 版本查询/ABI 版本 | 未支持 | CMake 项目版本为 1.0.0，但没有运行时版本或 ABI 协商接口 |
| 静态库 | 未支持 | 只构建 SHARED DLL |

## 5. 当前未封装的主要 CEF 能力

下表不是要求一次性封装全部 CEF，而是用于界定当前 SDK 的边界。

| 领域 | 缺少的典型能力 |
|---|---|
| 浏览器实例 | browser handle、多实例、窗口/标签页管理、popup 管理 |
| 导航 | LoadURL、后退、前进、刷新、停止、历史状态 |
| 页面事件 | load start/end/error、URL/title/favicon、loading state、console、renderer crash |
| JS 执行 | 带结果/异常的 Evaluate、指定 frame、异步完成回调、上下文生命周期 |
| 网络请求 | 请求/响应拦截、Header 修改、自定义协议、资源处理、离线资源、CORS 策略 |
| 会话与存储 | Cookie 管理、RequestContext、缓存清理、local storage 策略、隔离 profile |
| 下载 | 下载开始、进度、目标路径、暂停/取消 |
| UI 交互 | 右键菜单、JS dialog、文件选择、拖放、键盘快捷键、焦点/IME |
| 安全 | origin allowlist、证书错误、客户端证书、HTTP auth、权限请求、沙箱策略 |
| 开发调试 | DevTools 打开/关闭、远程调试端口、console 日志回调 |
| 输出能力 | 打印、打印到 PDF、截图、OSR、缩放/DPI |
| 运行配置 | User-Agent、语言、代理、GPU、日志级别、缓存目录、locale/resource 路径 |
| 稳定性 | renderer/gpu 进程崩溃恢复、browser close 状态机、超时/取消、资源上限 |
| 可观测性 | SDK 日志回调、错误码枚举、last-error、调用耗时和 IPC 指标 |

## 6. 已识别问题与优先级

### P0：进入真实业务前应修复

#### P0-1 JSBridge 缺少安全边界

- SDK 允许加载 http/https 页面，但 V8 注入和 IPC handler 没有 origin 白名单。
- 没有校验主 frame、browser id、source process、当前 URL 或方法级权限。
- 没有限制命名空间/方法名为合法 JS identifier，也没有在生成 JS/Schema 时完整转义名称。
- 沙箱被固定关闭。

影响：一旦页面可导航到不受信内容、出现 XSS，或加载了被替换的远程资源，页面脚本可能直接调用本地 C++ 能力。

建议：默认只允许明确配置的 `file://` 路径或 origin；在 renderer 和 browser 两侧都验证 browser/frame/origin；按模块设置 allowlist；不需要时不注入桥；重新评估沙箱与 CEF 升级。

#### P0-2 关闭顺序不完整

`ce_sdk_shutdown()` 调用 `CloseBrowser(true)` 后立即清空引用并执行 `CefShutdown()`。浏览器关闭是异步过程，当前实现没有等待 `OnBeforeClose`，也没有继续泵消息直到所有 browser 关闭。

影响：可能出现退出断言、崩溃、资源未清理或偶现进程残留。

建议：增加 `closing/closed` 状态；先请求关闭，收到最后一个 `OnBeforeClose` 后再允许 `CefShutdown`；明确宿主退出协议。

#### P0-3 HWND 子窗口缩放实现错误

`ce_sdk_on_size()` 忽略 `width/height` 并调用 `WasResized()`。CEF 120 的接口注释明确指出该函数仅用于 windowless rendering；当前工程通过 `SetAsChild` 创建的是有窗口浏览器。

建议：取得 `browser->GetHost()->GetWindowHandle()`，使用 `SetWindowPos`/`MoveWindow` 调整 CEF 子 HWND；同时处理最小化和 DPI 变化。

#### P0-4 错误信息被丢失

`handleRequest()` 中构造错误 JSON 的 lambda 按值捕获 `exc`，捕获发生时异常消息为空。后续 namespace 不存在、方法不存在、参数错误或 handler 报错时，通常只返回空错误文本。

建议：改为引用捕获，并统一错误结构，例如 `{code,message,details,requestId}`；添加自动化用例覆盖所有错误分支。

### P1：补齐公共契约与核心可用性

1. 修复 `CE_SDK_REGISTER`、`CE_SDK_METHOD`、`CE_SDK_PARAM_OPT`，或删除未承诺维护的旧宏。
2. 明确并统一 `jsapi.config.json` 格式、EXE/DLL 语义、失败重试和错误报告。
3. 真正实现或删除 `BINARY`、optional、`CE_SDK_MAX_RESULT` 等“声明有、实现无”的能力。
4. 让后端独立完成参数数量和类型校验，不能只依赖可被绕过的前端包装函数。
5. 为低层 handler 提供正式的参数描述和 callback/Promise 返回契约。
6. 引入 browser handle，消除所有功能对单个全局 `g_browser` 的依赖。
7. 提供创建完成、加载状态、关闭完成和崩溃事件。
8. 支持异步 handler、UI 线程投递、超时、取消及页面销毁时的 pending request 清理。
9. 给 `ce_sdk_execute_js` 增加 frame 选择、结果、异常和完成回调。
10. 建立清晰的错误码、版本查询、线程要求和 API 调用顺序。

### P2：向通用产品 SDK 演进

1. 导航、Cookie/RequestContext、下载、请求拦截、DevTools、dialog/context menu。
2. 可配置 CEF Settings、BrowserSettings、GPU、日志、缓存、代理、UA、locale。
3. 多 profile、多实例、popup、OSR、打印/PDF/截图等按产品场景选配。
4. 升级 CEF/Chromium，并形成定期升级和安全回归机制。
5. 增加 CI：公共 API 编译矩阵、单元测试、browser/renderer 集成测试、退出稳定性测试、安全用例。

## 7. 建议的修复与演进顺序

### 阶段 A：把现有最小闭环做正确

验收标准：

- 窗口连续缩放、最小化和恢复后尺寸正确。
- 关闭窗口至少重复 100 次无断言、崩溃、残留子进程。
- 所有错误分支能返回非空、结构化错误。
- 不受信 origin 和 iframe 无法调用原生桥。
- 公开宏要么有运行测试，要么从公共 API 移除。
- 参数缺失、类型错误、多余参数、null、optional、binary 的行为与文档完全一致。

### 阶段 B：形成可复用浏览器 SDK

建议先建立 `sdk instance -> browser handle -> frame/request` 的对象模型，再增加：

- 多实例和生命周期事件。
- 导航及加载状态。
- Promise/异步 handler 和 Evaluate JavaScript。
- 配置结构体、错误码、日志回调、版本接口。

### 阶段 C：按业务需要扩展 CEF 能力

不要机械地封装 CEF 全部接口。应根据产品场景选择网络拦截、Cookie、下载、DevTools、打印/截图、OSR 等模块，并让每个模块都有权限边界和集成测试。

## 8. 建议保留的现有设计

以下设计方向是合理的，可以在修复问题后继续沿用：

- 公共头与 CEF 私有头隔离，下游不直接依赖 CEF。
- `find_package` + imported target + 自动部署运行时的消费方式。
- Debug/Release 分配置包和 PDB 交付。
- JSBridge 使用 request id 的异步 IPC 回包模型。
- 类式模块注册、多命名空间和多级节点表达能力。
- 参数与结果使用 JSON，业务代码不直接接触 `CefValue`。
- 避免在 DLL 边界直接暴露 `std::string`/`std::vector` 对象布局的思路。

## 9. 最终判断

当前 `cef-sdk` **不是完整的 CEF SDK**，也还不能视为达到生产质量的浏览器组件。它更接近一个已经能编译、打包并跑通示例的 **CEF + JSBridge 原型框架**。

如果近期目标只是承载自有、受控的本地页面，优先完成 P0 和 P1 前半部分后，可以作为内部 SDK 使用。若目标是加载远程页面、支持多窗口或对外提供稳定 SDK，则需要先重构生命周期、实例模型和安全边界，再逐步扩充浏览器能力。
