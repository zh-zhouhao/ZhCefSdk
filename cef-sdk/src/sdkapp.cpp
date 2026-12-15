#include "sdkapp.h"

#include "v8_handler.h"
#include "global.h"
#include "sdk_ipc.h"

// SdkApp 是 CEF 多进程生命周期的入口。CEF 会在 browser 和 renderer 进程
// 分别调用这里的回调，SDK 借此把注册信息传给子进程并注入 JavaScript 桥接代码。

// 返回 browser 进程回调接口。
CefRefPtr<CefBrowserProcessHandler> SdkApp::GetBrowserProcessHandler() {
    return this;
}

// 返回 renderer 进程回调接口。
CefRefPtr<CefRenderProcessHandler> SdkApp::GetRenderProcessHandler() {
    return this;
}

// 设置所有 CEF 子进程使用的命令行开关。
void SdkApp::OnBeforeCommandLineProcessing(const CefString& process_type,
    CefRefPtr<CefCommandLine> command_line) {
    // 1. 关闭 GPU 和 GPU 合成，减少示例环境中的 GPU 进程依赖。
    command_line->AppendSwitch("disable-gpu");
    command_line->AppendSwitch("disable-gpu-compositing");
#ifdef _DEBUG
    // 2. Debug 配置允许 DevTools 页面连接 9222 端口。
    command_line->AppendSwitchWithValue(
        "remote-allow-origins", "http://127.0.0.1:9222");
#endif
}

// 将 browser 进程中的命名空间和签名表传给即将启动的 CEF 子进程。
void SdkApp::OnBeforeChildProcessLaunch(CefRefPtr<CefCommandLine> command_line) {
    // 1. 在锁内读取节点集合并生成参数签名表。
    std::string ns_list;
    std::string schema;
    {
        std::lock_guard<std::mutex> lock(global::g_mutex);
        for (const auto& name : global::g_namespaces) {
            if (!ns_list.empty()) ns_list += ",";
            ns_list += name;
        }
        schema = common::buildSchemaJsonLocked();
    }
    // 2. 传递命名空间列表。
    if (!ns_list.empty()) {
        command_line->AppendSwitchWithValue(global::kNsSwitch, ns_list);
    }
    // 3. 传递方法签名表。
    if (!schema.empty()) {
        command_line->AppendSwitchWithValue(global::kSchemaSwitch, schema);
    }
}

// 在 renderer 的 V8 环境中注册 JavaScript 到 browser 的桥接扩展。
void SdkApp::OnWebKitInitialized() {
    CefRegisterExtension("v8/native", jsapi::getRegisterExtensionsCode(), new SdkV8Handler());
}

// 处理 renderer 收到的 browser response，并交给 sdk_ipc 找回 JavaScript 回调。
bool SdkApp::OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame, CefProcessId source_process, CefRefPtr<CefProcessMessage> message) {
    // 1. 将 response 交给 renderer 侧 IPC 处理器。
    return sdk_ipc::onResponseMessage(browser, frame, message);
}
