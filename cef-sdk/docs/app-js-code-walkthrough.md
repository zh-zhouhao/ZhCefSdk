# app.js 代码解读

本文梳理 `demo/002_bidirectional_demo/resources/web/js/app.js` 的职责、执行顺序、双向调用链路及日志观察方式。

## 1. 文件职责

`app.js` 负责：

- 获取 HTML 页面中的输入框、按钮和日志区域；
- 注册“JS 调用 C++”按钮事件；
- 通过 `window.bridge` 调用 C++ `BridgeModule`；
- 向 `window` 暴露 `cppCallDemo.receiveFromCpp()`，供 C++ 主动调用；
- 使用 `requestId` 关联 C++ 请求与 JS 返回；
- 在页面日志区域展示调用过程。

配置文件 `demo/002_bidirectional_demo/config/jsapi.config.json` 将 C++ 模块映射到页面对象：

```json
{
  "002_bidirectional_demo": {
    "BridgeModule": "bridge"
  }
}
```

因此 C++ 的 `BridgeModule` 在页面中通过 `window.bridge` 访问。

## 2. 页面加载与初始化

HTML 使用以下方式加载脚本：

```html
<script src="js/app.js" defer></script>
```

`defer` 保证执行 `app.js` 时 HTML 已解析完成。脚本首先获取三个页面元素：

| 变量 | HTML 元素 | 用途 |
|---|---|---|
| `logElement` | `#log` | 显示调用日志 |
| `echoInput` | `#echoInput` | 输入发送给 C++ 的文字 |
| `callCppButton` | `#callCppButton` | 触发 JS 调用 C++ |

随后脚本检查 `window.bridge`：

- 不存在：在页面中报告初始化失败；
- 存在：调用 `bridge.pageReady(callback)`，通知 C++ 页面已经可以接收调用。

C++ 收到 `pageReady` 后将 `g_page_ready` 设置为 `true`，原生菜单才可以安全调用 JS。

## 3. 页面日志

`appendLog(title, value)` 完成以下工作：

1. 将字符串直接用于显示；
2. 将对象格式化为便于阅读的 JSON；
3. 把带时间和标题的内容追加到页面 `#log` 区域；
4. 把日志区域滚动到最后一条记录。

对象通过以下代码格式化：

```js
JSON.stringify(value, null, 2)
```

最后一个参数 `2` 表示使用两个空格缩进。页面使用 `textContent`，日志内容不会被当作 HTML 执行。

## 4. JS 调用 C++

点击 `#callCppButton` 后执行 `callCppFromJs()`：

```text
读取 echoInput.value
  → 记录“JS -> C++ 请求”
  → window.bridge.echo(text, callback)
  → C++ BridgeModule::echo()
  → callback(result)
  → 记录“C++ -> JS callback 返回”
```

`echo()` 的返回值不是 JavaScript 同步 `return` 的结果，而是由最后一个 callback 参数异步接收。

## 5. C++ 调用 JS 并等待返回

脚本把入口显式挂载到全局对象：

```js
window.cppCallDemo = {
  receiveFromCpp(requestId, payload) {
    // ...
  }
};
```

挂载到 `window` 后，C++ 才能通过 `ce_sdk_execute_js()` 执行下面的代码：

```js
window.cppCallDemo.receiveFromCpp(requestId, payload);
```

当前 C++ 载荷结构为：

```json
{
  "message": "来自 C++ 的计算请求",
  "numbers": [6, 7],
  "sentAt": "本地时间"
}
```

JS 使用 `reduce()` 计算 `numbers` 的总和：

```js
payload.numbers.reduce((total, value) => total + value, 0)
```

然后生成结果：

```js
{
  message: "JS 已处理：...",
  sum: 13,
  handledAt: "UTC ISO 时间"
}
```

结果通过以下调用返回 C++：

```js
window.bridge.returnToCpp(requestId, result, acknowledgement => {
  // C++ 确认回调
});
```

完整链路为：

```text
原生菜单
  → C++ 创建 requestId 和 payload
  → C++ 执行 window.cppCallDemo.receiveFromCpp(...)
  → JS 计算结果
  → bridge.returnToCpp(requestId, result, callback)
  → C++ 根据 requestId 匹配待处理请求
  → C++ 返回 acknowledgement
  → JS callback 记录确认结果
```

`requestId` 用于在存在多个并发请求时关联请求和返回结果。

## 6. 推荐断点

适合在 DevTools Sources 中观察的断点位置：

- `callCppFromJs()` 读取输入的位置；
- `window.bridge.echo()` 调用前；
- `echo()` 的 callback 内；
- `receiveFromCpp()` 入口；
- `reduce()` 计算结果的位置；
- `window.bridge.returnToCpp()` 调用前；
- `returnToCpp()` 的 acknowledgement callback 内；
- `pageReady()` callback 内。

调试步骤：

1. 启动 Debug 版 Demo；
2. 打开 `http://127.0.0.1:9222`；
3. 选择 `002_bidirectional_demo` 页面；
4. 在 Sources 中打开 `app.js` 并点击行号设置断点；
5. 回到 Demo 触发网页按钮或原生菜单。

常用按键：`F8` 继续、`F10` 单步跳过、`F11` 进入函数、`Shift+F11` 跳出函数。

## 7. 调试注意事项

- DevTools 中实际执行的是构建目录下复制后的 `demo/out/build/windows-x64/bin/Debug/002_bidirectional_demo/resources/web/js/app.js`；修改源码后需要重新部署资源或重新构建 Demo。
- `payload.numbers` 应当是数组，否则 `reduce()` 会抛出异常并在 DevTools Console 中显示。
- callback 是异步边界，排查问题时应分别观察“发起调用”和“callback 返回”两处日志。

## 8. 源码备注说明

源码只在以下关键位置保留备注，避免逐行翻译代码造成干扰：

- DOM 元素可安全获取的原因；
- `appendLog()` 的职责；
- 两条 JS/C++ 调用链路的入口；
- 为什么必须把 C++ 调用入口挂载到 `window`；
- `reduce()` 初始值的含义；
- `requestId` 的关联作用；
- `window.bridge` 的来源以及 `pageReady()` 握手的目的。
