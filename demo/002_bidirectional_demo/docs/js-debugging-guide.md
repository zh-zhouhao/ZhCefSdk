# 002_bidirectional_demo JavaScript 调试手册

本文说明如何调试 `002_bidirectional_demo/resources/web/js/app.js`，包括连接 CEF DevTools、设置断点、观察 JS/C++ 双向调用，以及处理常见连接问题。

## 1. 调试方式说明

当前工程同时使用两套调试器：

| 调试对象 | 调试工具 | 用途 |
|---|---|---|
| C++ | VS Code 的 `cppvsdbg` | 调试 `main.cpp` 和 `cef_sdk` |
| HTML、CSS、JavaScript | CEF DevTools | 调试 `app.js`、DOM、样式和页面请求 |

VS Code 中现有的 `F5` 配置主要负责启动程序和调试 C++。JavaScript 断点需要在 CEF DevTools 的 Sources 面板中设置，两套调试器可以同时使用。

## 2. 工程中的调试开关

Debug 版 `cef_sdk` 在 `src/cef_sdk.cpp` 中开启远程调试端口：

```cpp
#ifdef _DEBUG
settings.remote_debugging_port = 9222;
#endif
```

`src/sdkapp.cpp` 允许本地 DevTools 页面连接该端口：

```cpp
#ifdef _DEBUG
command_line->AppendSwitchWithValue(
    "remote-allow-origins", "http://127.0.0.1:9222");
#endif
```

两项配置缺一不可，并且都限定在 Debug 构建中。Release 版本默认不开放调试端口。

## 3. 首次构建或 SDK 修改后的构建

修改过 `cef-sdk` 后，应先停止正在运行的 Demo，重新构建并安装 Debug SDK：

```powershell
cd cef-sdk
cmake --preset windows-x64
cmake --build --preset install-debug --parallel
```

然后重新部署并构建 Demo：

```powershell
cd ..\demo
cmake --preset windows-x64
cmake --build --preset debug `
  --target 002_bidirectional_demo `
  --clean-first --parallel
```

使用 `--clean-first` 可以确保更新后的 `cef_sdk.dll` 和页面资源被重新复制到 Demo 运行目录。

## 4. 启动 DevTools

1. 在 VS Code 的“运行和调试”中选择 `Debug 002_bidirectional_demo`。
2. 按 `F5` 启动 Demo，等待页面显示“JSBridge 初始化完成”。
3. 使用 Chrome 或 Edge 打开：

   ```text
   http://127.0.0.1:9222
   ```

4. 在目标列表中点击标题为 `002_bidirectional_demo` 的页面。
5. 打开的 DevTools 即连接到 Demo 内部的 CEF 页面。

必须先启动 Demo，再访问 `9222`。Demo 关闭或重新启动后，旧的调试连接会失效，需要重新打开目标页面。

## 5. 打开 app.js 并设置断点

1. 在 DevTools 中选择 **Sources**。
2. 按 `Ctrl+P`。
3. 输入 `app.js` 并选择当前页面的脚本。
4. 点击代码左侧行号设置断点。
5. 回到 Demo，点击网页按钮或原生菜单触发代码。

断点命中后，右侧面板可以观察：

| 面板 | 作用 |
|---|---|
| Scope | 查看局部变量、闭包和全局变量 |
| Watch | 持续观察指定表达式 |
| Call Stack | 查看函数调用栈 |
| Breakpoints | 启用、禁用或删除断点 |

常用调试快捷键：

| 快捷键 | 操作 |
|---|---|
| `F8` | 继续运行 |
| `F10` | 单步跳过，不进入函数内部 |
| `F11` | 单步进入函数内部 |
| `Shift+F11` | 跳出当前函数 |
| `Ctrl+F8` | 禁用或启用全部断点 |

## 6. 推荐断点位置

### 6.1 JS 调用 C++

在 `callCppFromJs()` 中设置断点：

```js
function callCppFromJs() {
  const text = echoInput.value; // 断点 1：检查页面输入

  window.bridge.echo(text, result => {
    // 断点 2：检查 C++ 返回的 result
    appendLog('C++ -> JS callback 返回', result);
  });
}
```

触发方式：点击页面中的“JS 调用 C++”按钮。

调用链路：

```text
按钮 click
  → callCppFromJs()
  → window.bridge.echo()
  → C++ BridgeModule::echo()
  → JS callback(result)
```

### 6.2 C++ 调用 JS

在 `receiveFromCpp()` 中设置断点：

```js
receiveFromCpp(requestId, payload) {
  // 断点 1：检查 requestId 和 payload

  const result = {
    message: `JS 已处理：${payload.message}`,
    sum: payload.numbers.reduce((total, value) => total + value, 0),
    handledAt: new Date().toISOString()
  };

  // 断点 2：检查 JS 计算出的 result
  window.bridge.returnToCpp(requestId, result, acknowledgement => {
    // 断点 3：检查 C++ 的确认信息
    appendLog('C++ 收到 JS 返回后的 callback 确认', acknowledgement);
  });
}
```

触发方式：点击原生窗口菜单“**双向调用 → C++ 调用 JS（等待返回）**”。

调用链路：

```text
原生菜单
  → C++ ce_sdk_execute_js()
  → window.cppCallDemo.receiveFromCpp()
  → JS 计算 result
  → window.bridge.returnToCpp()
  → C++ BridgeModule::returnToCpp()
  → JS acknowledgement callback
```

### 6.3 页面初始化

在 `pageReady()` callback 中设置断点：

```js
window.bridge.pageReady(result => {
  // 检查 C++ 是否确认页面就绪
  logElement.textContent = 'JSBridge 初始化完成';
});
```

该断点在页面创建或刷新时触发。

## 7. 使用条件断点

如果只想在特定请求上暂停，可以右键行号选择 **Add conditional breakpoint**。

例如只观察指定请求：

```js
requestId === 3
```

只观察数组计算结果异常的情况：

```js
!Array.isArray(payload.numbers)
```

条件表达式为 `true` 时才会暂停，可以减少重复操作产生的干扰。

## 8. 使用 debugger 语句

也可以临时在源码中加入：

```js
debugger;
```

当 DevTools 已连接时，执行到该语句会自动暂停。排查结束后应删除 `debugger;`，不要提交到正式代码。

## 9. 在 Console 中检查状态

断点暂停后，可以在 Console 中执行表达式：

```js
text
requestId
payload
result
window.bridge
window.cppCallDemo
```

也可以直接验证数组计算：

```js
payload.numbers.reduce((total, value) => total + value, 0)
```

Console 中执行表达式不会修改源码，但赋值操作会改变当前运行状态，调试时需要注意。

## 10. 源文件与运行文件

开发时编辑的源文件是：

```text
demo/002_bidirectional_demo/resources/web/js/app.js
```

CEF 实际加载的是构建时复制到 EXE 旁边的文件：

```text
demo/out/build/windows-x64/bin/Debug/
  002_bidirectional_demo/resources/web/js/app.js
```

因此修改源码后需要重新构建或复制资源，并重新启动或刷新页面。如果 Sources 中显示的代码与源码不一致，优先检查运行目录中的副本是否已经更新。

## 11. 常见问题

### 11.1 无法访问 127.0.0.1:9222

可能原因：

- Demo 尚未启动；
- 当前运行的是 Release 版本；
- 新版 `cef_sdk.dll` 没有部署到 Demo 运行目录；
- 9222 端口被其他程序占用。

可以使用 PowerShell 检查端口：

```powershell
Get-NetTCPConnection -LocalPort 9222 -ErrorAction SilentlyContinue
```

### 11.2 WebSocket disconnected

如果 DevTools 显示：

```text
Debugging connection was closed. Reason: WebSocket disconnected
```

先检查以下情况：

1. Demo 是否已经退出或重新启动；
2. 是否仍然打开的是旧目标页面；
3. `remote-allow-origins` 是否已经编译并部署；
4. `cef.log` 中是否存在 `Rejected an incoming WebSocket connection`。

Demo 仍在运行但出现来源拒绝时，确认使用的是：

```cpp
command_line->AppendSwitchWithValue(
    "remote-allow-origins", "http://127.0.0.1:9222");
```

修复后停止 Demo、重新构建 SDK 和 Demo，再从 `http://127.0.0.1:9222` 重新进入目标。

### 11.3 断点没有命中

依次检查：

1. 断点是否设置在可执行语句上，而不是空行或只有注释的行；
2. 是否打开了当前 Demo 对应的调试目标；
3. Sources 中的 `app.js` 是否为运行目录里的最新副本；
4. 设置断点后是否执行了对应网页按钮或原生菜单；
5. 页面或 Renderer 是否已重新创建，导致原连接和断点失效。

### 11.4 修改源码后页面没有变化

先停止 Demo，然后强制重新部署当前目标：

```powershell
cd demo
cmake --build --preset debug `
  --target 002_bidirectional_demo `
  --clean-first --parallel
```

重新按 `F5` 启动后，再打开新的 DevTools 目标。

### 11.5 同时启动多个 Demo

两个 Debug Demo 共用 `9222` 端口时会产生冲突。调试 JavaScript 时只保留一个 Demo 主进程，关闭另一个 Demo 后再启动目标程序。

## 12. 安全注意事项

- 远程调试端口只应在 Debug 构建中启用；
- `remote-allow-origins` 使用精确的本地地址，不建议在产品代码中设置为 `*`；
- 不要把调试端口暴露到非受信任网络；
- Release 交付前应确认 `9222` 没有监听。

## 13. 最短调试流程

```text
停止旧 Demo
  → F5 启动 Debug 002_bidirectional_demo
  → 打开 http://127.0.0.1:9222
  → 进入 002_bidirectional_demo
  → Sources / Ctrl+P / app.js
  → 设置断点
  → 回到 Demo 触发按钮或菜单
  → 在 Scope、Watch、Call Stack 中检查状态
```
