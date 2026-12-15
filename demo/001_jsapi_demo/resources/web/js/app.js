'use strict';

// 这个页面不是通过 HTTP 服务加载的，而是由 CEF 以 file:/// URL 加载。
// cef_sdk 在页面初始化阶段注入 text、math 和 task 三个 JSAPI 对象。

const outputElement = document.getElementById('out');
const titleInput = document.getElementById('titleInput');
const customTitleButton = document.getElementById('customTitleButton');

// 格式化 JSAPI 回调结果，并显示到页面的 <pre> 元素。
function showOutput(value) {
  // 1. 将字符串或对象统一转换为格式化 JSON 文本。
  outputElement.textContent = JSON.stringify(value, null, 2);
}

// 按钮的 data-action 值对应这里的键名。
// 每个调用的最后一个参数都是回调函数，C++ 通过该回调把结果交回页面。
const actions = {
  // 对应 TextModule -> window.text -> normalizeTitle
  normalizeTitle: () => window.text.normalizeTitle('  CEF SDK Demo  ', showOutput),
  // 对应 MathModule -> window.math -> multiply
  multiply: () => window.math.multiply(6, 7, showOutput),
  // 对应 MathModule -> window.math -> fibonacci
  fibonacci: () => window.math.fibonacci(10, showOutput),
  // 对应 MathModule 注册的 GeometryModule 子节点
  squareArea: () => window.math.GeometryModule.squareArea(5, showOutput),
  // 对应 GeometryModule 注册的 SolidGeometryModule 子节点
  cubeVolume: () => window.math.GeometryModule.SolidGeometryModule.cubeVolume(3, showOutput),
  // 第一个参数是任务标题，第二个参数是 JSON 元数据，最后一个参数是回调
  createTask: () => window.task.createTask(
    '整理 SDK 示例',
    { priority: 'normal', owner: 'demo' },
    showOutput
  )
};

// 给快捷按钮绑定统一的点击处理器，并捕获调用入口处的同步错误。
document.querySelectorAll('[data-action]').forEach(button => {
  button.addEventListener('click', () => {
    // 1. 根据 data-action 查找对应的 JSAPI 调用。
    const action = actions[button.dataset.action];
    if (!action) {
      showOutput({ error: `未知示例：${button.dataset.action}` });
      return;
    }
    // 2. 执行调用并把同步错误显示到页面。
    try {
      action();
    } catch (error) {
      showOutput({ error: error.message });
    }
  });
});

// 读取标题输入框内容，调用 window.text.normalizeTitle 并显示返回值。
customTitleButton.addEventListener('click', () => {
  // 1. 读取用户输入。
  const title = titleInput.value;
  if (!title.trim()) {
    showOutput({ error: '请输入文档标题' });
    return;
  }
  // 2. 将字符串参数传入 C++，由 showOutput 接收 callback 结果。
  window.text.normalizeTitle(title, showOutput);
});

// 检查配置映射生成的 JSAPI 对象树是否完整。
const bridgeReady =
  window.text && window.math && window.math.GeometryModule &&
  window.math.GeometryModule.SolidGeometryModule && window.task;
showOutput(bridgeReady
  ? { ready: true, message: 'JSAPI 初始化完成，请点击按钮调用。' }
  : { ready: false, error: 'JSAPI 初始化失败，请检查 jsapi.config.json。' });
