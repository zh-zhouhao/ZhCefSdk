#ifndef CE_SDK_CLIENT_H
#define CE_SDK_CLIENT_H

#include "include/cef_client.h"
#include "global.h"
#include "sdk_ipc.h"

// browser 进程中的浏览器客户端。
// 它保存浏览器实例，并把 renderer 发来的 JSAPI 请求交给 sdk_ipc 处理。
class SdkClient : public CefClient,
                  public CefLifeSpanHandler,
                  public CefDisplayHandler,
                  public CefLoadHandler {
public:
    SdkClient() = default;

    // 返回浏览器生命周期回调接口。
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }

    // 返回页面显示回调接口。
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }

    // 返回页面加载回调接口。
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }

    // 保存 CEF 创建完成的浏览器实例。
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override {
        // 1. 浏览器真正创建完成后才保存句柄，之前 g_browser 仍为空。
        global::g_browser = browser;
    }

    // 清除即将关闭的浏览器实例。
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override {
        // 1. 关闭回调到达后清空全局句柄，避免继续使用已关闭实例。
        global::g_browser = nullptr;
    }

    // 接收 renderer 发来的 JSAPI 请求。
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,
                                  CefRefPtr<CefFrame> frame,
                                  CefProcessId source_process,
                                  CefRefPtr<CefProcessMessage> message) override {
        return sdk_ipc::onRequestMessage(browser, frame, message);
    }

private:
    IMPLEMENT_REFCOUNTING(SdkClient);
};

#endif // CE_SDK_CLIENT_H
