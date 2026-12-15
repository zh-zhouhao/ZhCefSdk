'use strict';

// 缓存页面元素。index.html 使用 defer 加载本脚本，因此执行到这里时 DOM 已解析完成。
const logElement = document.getElementById('log');
const echoInput = document.getElementById('echoInput');
const callCppButton = document.getElementById('callCppButton');

// 将字符串或对象追加到页面日志，并滚动到最新记录。
function appendLog(title, value) {
  // 1. 将对象格式化为可读文本。
  const text = typeof value === 'string' ? value : JSON.stringify(value, null, 2);
  // 2. 追加时间、标题和内容。
  logElement.textContent += `\n\n[${new Date().toLocaleTimeString()}] ${title}\n${text}`;
  // 3. 滚动到日志底部。
  logElement.scrollTop = logElement.scrollHeight;
}

// 发起 JS 到 C++ 的 bridge.echo 调用，并通过 callback 接收结果。
function callCppFromJs() {
  // 1. 读取输入并记录请求。
  const text = echoInput.value;
  appendLog('JS -> C++ 请求', { method: 'bridge.echo', text });
  // 2. 调用 C++ 方法并记录异步返回值。
  window.bridge.echo(text, result => {
    appendLog('C++ -> JS callback 返回', result);
  });
}

// 提供 C++ 通过 ce_sdk_execute_js() 调用的全局 JavaScript 入口。
window.cppCallDemo = {
  // 接收 C++ 请求，执行 JavaScript 计算，并把结果送回 C++。
  receiveFromCpp(requestId, payload) {
    // 1. 记录 C++ 传入的请求 ID 和 payload。
    appendLog('C++ -> JS 调用', { requestId, payload });

    // 2. 使用 payload.numbers 计算总和。
    const result = {
      message: `JS 已处理：${payload.message}`,
      sum: payload.numbers.reduce((total, value) => total + value, 0),
      handledAt: new Date().toISOString()
    };
    appendLog('JS 计算完成，准备返回 C++', result);

    // 3. 使用原 requestId 关联请求和返回，并等待 C++ 确认 callback。
    window.bridge.returnToCpp(requestId, result, acknowledgement => {
      appendLog('C++ 收到 JS 返回后的 callback 确认', acknowledgement);
    });
  }
};

// 绑定页面按钮，启动 JS -> C++ -> JS callback 链路。
callCppButton.addEventListener('click', callCppFromJs);

// 检查 cef_sdk 根据 jsapi.config.json 注入的 window.bridge。
if (!window.bridge) {
  logElement.textContent = 'JSBridge 初始化失败：window.bridge 不存在';
} else {
  // 页面和 Bridge 就绪后通知 C++，原生菜单随后才能安全调用 JS。
  window.bridge.pageReady(result => {
    logElement.textContent = 'JSBridge 初始化完成';
    appendLog('JS -> C++ pageReady callback', result);
  });
}
