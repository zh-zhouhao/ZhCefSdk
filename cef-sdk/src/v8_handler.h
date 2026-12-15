#ifndef CE_SDK_V8_HANDLER_H
#define CE_SDK_V8_HANDLER_H

#include "util/util.h"
#include "include/cef_v8.h"
#include "global.h"

// ---------------------------------------------------------------------------
// render 进程：V8 handler。前端调用 window.native.invoke(...) 最终落到这里。
// 只负责把请求打包成 CefProcessMessage 发给 browser 进程，不做业务。
// 生成的每个命名空间方法会调用同一个 native.sendRequest 函数，
// 参数布局为 requestId、命名空间、方法名和 JSON 参数字符串。
// ---------------------------------------------------------------------------
class SdkV8Handler : public CefV8Handler {
public:
    // 将 JavaScript 的 sendRequest 调用转换成发往 browser 进程的请求消息。
    bool Execute(const CefString& name,
                 CefRefPtr<CefV8Value> object,
                 const CefV8ValueList& arguments,
                 CefRefPtr<CefV8Value>& retval,
                 CefString& exception) override {
        // 1. 只处理扩展声明的 sendRequest 函数。
        if (name == "sendRequest") {

            // 2. 获取当前 V8 上下文和浏览器实例。
            CefRefPtr<CefV8Context> ctx = CefV8Context::GetCurrentContext();
            if (!ctx) {
                return false;
            }
            CefRefPtr<CefBrowser> browser = ctx->GetBrowser();
            if (!browser) {
                return false;
            }

            // 3. 校验调用参数数量。
            if (arguments.size() < 4) {
                return false;
            }

            // 4. 读取请求 ID、命名空间、方法名和 JSON 参数。
            int id = arguments[0]->GetIntValue();
            CefString ns = arguments[1]->GetStringValue();
            CefString method = arguments[2]->GetStringValue();
            CefString params = arguments[3]->GetStringValue();

            // 5. 创建进程消息并写入四个请求字段。
            CefRefPtr<CefProcessMessage> msg =
                CefProcessMessage::Create(global::kRequestMessage);
            msg->GetArgumentList()->SetInt(0, id);
            msg->GetArgumentList()->SetString(1, ns);
            msg->GetArgumentList()->SetString(2, method);
            msg->GetArgumentList()->SetString(3, params);

            CefRefPtr<CefFrame> frame = browser->GetMainFrame();
            if (!frame) {
                return false;
            }
            frame->SendProcessMessage(PID_BROWSER, msg);

            // 6. 发往 browser 后立即返回，真正结果通过 response 消息异步回调。
            retval = CefV8Value::CreateUndefined();
            return true;
        }
        return false;
    }

private:
    IMPLEMENT_REFCOUNTING(SdkV8Handler);
};

#endif /* CE_SDK_V8_HANDLER_H */
