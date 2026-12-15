# cef-sdk demos

该目录中的每个示例都是独立工程，工程目录和工程名称统一以三位数字 ID 开头。
示例只消费 `cef-sdk` 安装包，不直接引用 SDK 源码或 CEF 头文件。

## 工程目录

```text
demo/
├─ CMakeLists.txt                    顶层公共规则和子工程入口
├─ CMakePresets.json
├─ 001_jsapi_demo/
│  ├─ CMakeLists.txt                 工程：001_jsapi_demo
│  ├─ src/main.cpp
│  ├─ config/jsapi.config.json
│  └─ resources/web/                 独立的 HTML/CSS/JS 前端资源
├─ 002_bidirectional_demo/
│  ├─ CMakeLists.txt                 工程：002_bidirectional_demo
│  ├─ src/main.cpp
│  ├─ config/jsapi.config.json
│  └─ resources/web/                 独立的 HTML/CSS/JS 前端资源
└─ out/
```

新增示例时使用下一个三位数字 ID，并保持目录名、CMake `project()` 名称和
可执行文件名称一致，例如 `003_message_router_demo`。

## 构建

先在相邻的 `cef-sdk` 目录生成 Debug/Release 安装包：

```powershell
Push-Location ../cef-sdk
cmake --workflow --preset package-all
Pop-Location
```

然后在本目录执行：

```powershell
cmake --workflow --preset package-all
```

也可只构建一种配置或指定一个工程：

```powershell
cmake --preset windows-x64
cmake --build --preset debug --parallel
cmake --build --preset release --parallel
cmake --build --preset debug --target 002_bidirectional_demo
```

## 在 VS Code 中调试

使用 VS Code 打开包含 `cef-sdk` 和 `demo` 的工作区根目录：

```powershell
code .
```

安装工作区推荐的 Microsoft C/C++ 扩展后，在“运行和调试”中选择
`Debug 001_jsapi_demo` 或 `Debug 002_bidirectional_demo`，设置断点并按 `F5`。

工作区根目录的 `.vscode/launch.json` 会调用
`demo/scripts/vscode-debug.ps1`。脚本会自动执行以下工作：

1. 首次运行时检查并生成相邻的 `cef-sdk` 安装包。
2. 使用 `windows-x64` Preset 配置 Demo。
3. 只编译所选示例的 Debug 目标并部署其 CEF 运行时。
4. 从示例自己的运行目录启动 Visual Studio Windows 调试器。

也可以在 VS Code 终端中单独验证构建脚本：

```powershell
.\demo\scripts\vscode-debug.ps1 -Target 002_bidirectional_demo
```

## 运行

每个工程的安装包相互隔离，目录中包含自己的配置和完整 CEF 运行时：

```text
out/package/demo/
├─ 001_jsapi_demo/
│  ├─ bin/001_jsapi_demo.exe
│  └─ debug/bin/001_jsapi_demo.exe
└─ 002_bidirectional_demo/
   ├─ bin/002_bidirectional_demo.exe
   └─ debug/bin/002_bidirectional_demo.exe
```

## 002 双向调用示例

`002_bidirectional_demo` 演示两条完整链路：

```text
页面按钮：JS -> C++ BridgeModule::echo -> JS callback
原生菜单：C++ -> ExecuteJavaScript -> JS 计算 -> bridge.returnToCpp -> C++ -> JS callback
```

启动后可以点击页面中的“JS 调用 C++”按钮，也可以点击窗口菜单
“双向调用 -> C++ 调用 JS（等待返回）”。第二条链路使用请求 ID 关联调用和返回，
C++ 收到返回后会修改窗口标题并向 JS 返回确认对象。

`app.js` 的逐段代码说明、双向调用时序、页面日志和断点建议见
[`cef-sdk/docs/app-js-code-walkthrough.md`](../cef-sdk/docs/app-js-code-walkthrough.md)。
完整的 JavaScript 调试步骤和常见问题排查见
[`002_bidirectional_demo/docs/js-debugging-guide.md`](002_bidirectional_demo/docs/js-debugging-guide.md)。

两个示例的前端源码都位于各自的 `resources/web/`，构建和安装时由 CMake
自动复制到 EXE 旁的 `resources/web/`。C++ 不再内嵌整页 HTML，而是根据
可执行文件位置加载对应的 `resources/web/index.html`。
