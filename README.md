# ZhCefSdk

ZhCefSdk 是一个面向 Windows x64 的 C++ SDK，用于在 Win32 窗口中嵌入 Chromium Embedded Framework（CEF）。它将浏览器生命周期和 JavaScript ↔ C++ 通信封装在 `cef_sdk.dll` 中，让桌面应用可以用 HTML、CSS 和 JavaScript 构建界面，并通过 JSAPI 调用原生 C++ 功能。

## 功能

- 在 Win32 窗口中创建 CEF 浏览器，处理窗口尺寸变化和浏览器关闭。
- 通过 `jsapi.config.json` 将 C++ 模块映射为页面中的 JavaScript 对象，支持多级命名空间和异步回调。
- 从 C++ 执行页面脚本，并通过 JSAPI 将执行结果异步传回 C++。双向调用示例展示了如何用请求 ID 关联调用与结果。
- 提供 Debug 和 Release 的 CMake 安装包，支持 `find_package` 和 CEF 运行时自动部署。

## 示例

| 示例 | 可以体验什么 |
| --- | --- |
| [001_jsapi_demo](demo/001_jsapi_demo/) | 在页面点击「计算 6 × 7」，查看 C++ 返回的结果 `42`。示例也演示了嵌套模块和 JSON 参数。 |
| [002_bidirectional_demo](demo/002_bidirectional_demo/) | 点击页面中的「JS 调用 C++」查看回调结果，再从窗口菜单选择「双向调用 → C++ 调用 JS（等待返回）」，观察页面日志和窗口标题变化。 |

## 快速开始

需要 Windows x64、Visual Studio 2022（安装「使用 C++ 的桌面开发」工作负载和 Windows SDK）和 CMake 3.25 或更高版本。

### 1. 克隆仓库并准备 CEF

```powershell
git clone https://github.com/zh-zhouhao/ZhCefSdk.git
Set-Location .\ZhCefSdk
```

下载 CEF 120.1.10（Chromium 120.0.6099.129）的 Windows x64 标准发行包。[下载 CEF 二进制包](https://cef-builds.spotifycdn.com/cef_binary_120.1.10%2Bg3ce3184%2Bchromium-120.0.6099.129_windows64.tar.bz2)

将发行包解压到仓库根目录，使 `cef_binary_120.1.10+g3ce3184+chromium-120.0.6099.129_windows64/` 与 `cef-sdk/`、`demo/` 同级。确认 `CMakeLists.txt`、`include/`、`Debug/`、`Release/` 和 `Resources/` 都直接位于 CEF 目录内。

### 2. 构建 SDK 和示例

在仓库根目录打开 PowerShell，先生成 SDK 安装包，再构建使用该安装包的示例。两个工作流都会构建并安装 Debug 和 Release。

```powershell
Push-Location .\cef-sdk
cmake --workflow --preset package-all
Pop-Location

Push-Location .\demo
cmake --workflow --preset package-all
Pop-Location
```

SDK 安装包位于 `cef-sdk/out/package/cef-sdk/`，示例位于 `demo/out/package/demo/`。每个示例的运行目录均包含所需的 CEF 运行时、JSAPI 配置和网页资源。

### 3. 运行示例

从仓库根目录启动 Release 版本。

```powershell
& '.\demo\out\package\demo\001_jsapi_demo\bin\001_jsapi_demo.exe'
& '.\demo\out\package\demo\002_bidirectional_demo\bin\002_bidirectional_demo.exe'
```

Debug 版本位于各示例的 `debug/bin/`。VS Code 的 F5 调试配置见 [示例文档](demo/README.md#在-vs-code-中调试)。

## 接入自己的应用

公共头文件为 `<cef_sdk/cef_sdk.h>`。配置应用时，将 SDK 安装目录传给 `CMAKE_PREFIX_PATH`，并在应用的 CMake 工程中加入以下配置，其中 `my_app` 是应用已有的目标。

```cmake
find_package(cef_sdk CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE cef_sdk::cef_sdk)
cef_sdk_deploy_runtime(my_app)
```

`cef_sdk_deploy_runtime()` 会将当前构建配置对应的 SDK、CEF DLL 和资源复制到应用的可执行文件旁。宿主应用、SDK 和 CEF 须使用匹配的 x64 Debug 或 Release 配置。

## 文档

- [SDK 构建、打包与 JSAPI 注册](cef-sdk/README.md)
- [示例构建、运行与 VS Code 调试](demo/README.md)
- [双向调用示例的 JavaScript 代码解析](cef-sdk/docs/app-js-code-walkthrough.md)
- [CEF DevTools 调试步骤](demo/002_bidirectional_demo/docs/js-debugging-guide.md)
