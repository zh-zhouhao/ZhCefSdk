#ifndef CE_SDK_SDKAPP_H
#define CE_SDK_SDKAPP_H

#include "include/cef_app.h"

// ---------------------------------------------------------------------------
// CefApp：browser 与 renderer 进程共用，通过各 handler 分发。
// 同一个 SdkApp 对象会在不同 CEF 进程中分别执行对应回调。
// ---------------------------------------------------------------------------
class SdkApp : public CefApp,
               public CefBrowserProcessHandler,
               public CefRenderProcessHandler {
public:
    SdkApp() = default;

    // 返回 browser 进程回调接口。
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override;

    // 返回 renderer 进程回调接口。
    CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override;

    // 设置 CEF 子进程命令行开关。
    void OnBeforeCommandLineProcessing(const CefString& process_type,
        CefRefPtr<CefCommandLine> command_line) override;

    // 在子进程启动前传递命名空间列表和 JSAPI 签名表。
    void OnBeforeChildProcessLaunch(CefRefPtr<CefCommandLine> command_line) override;

    // 在 renderer 的 V8 环境中注册 JavaScript 桥接扩展。
    void OnWebKitInitialized() override;

    // 处理 renderer 收到的 browser response。
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,CefRefPtr<CefFrame> frame,
        CefProcessId source_process, CefRefPtr<CefProcessMessage> message) override;

private:
    IMPLEMENT_REFCOUNTING(SdkApp);
};

#endif /* CE_SDK_SDKAPP_H */
