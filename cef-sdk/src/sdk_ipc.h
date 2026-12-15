#ifndef CE_SDK_IPC_H
#define CE_SDK_IPC_H

#include "include/cef_base.h"
#include "include/cef_app.h"
#include "include/cef_client.h"
#include "include/cef_browser.h"
#include "include/cef_frame.h"
#include "include/cef_process_message.h"

namespace sdk_ipc {
// browser 进程入口：解析 renderer 的请求，查找并调用 C++ handler，
// 再把结果封装成 response 消息发回原 frame。
bool onRequestMessage(CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame, CefRefPtr<CefProcessMessage> message);

// renderer 进程入口：接收 browser 的结果，定位对应命名空间对象，
// 调用对象上的 _resolve(id, resultJson) 完成 JavaScript 回调。
bool onResponseMessage(CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame, CefRefPtr<CefProcessMessage> message);
}

#endif
