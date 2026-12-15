#include "sdk_ipc.h"

#include "global.h"
#include "util/util.h"
#include "third_party/nlohmann/json.hpp"
#include "cef_sdk/jsapi.h"
#include "include/cef_v8.h"
#include <sstream>

// JSAPI 调用采用两段式进程通信：
//
//   renderer  --ce_sdk_request-->  browser
//   browser   --ce_sdk_response->  renderer
//
// renderer 只负责收集 JavaScript 参数和保存回调，业务 handler 始终在 browser
// 进程执行。这样注册表和业务对象不需要暴露给网页进程。

namespace {
// 在 browser 进程注册表中查找方法，并复制出本次调用所需的条目。
bool getEntry(const std::string& ns, const std::string& method, 
    common::HandlerEntry& entry, jsapi::ce_sdk_exception& exc) {
    // 1. 在锁内读取注册表。
    std::lock_guard<std::mutex> lock(global::g_mutex);
    auto nsIt = global::g_handlers.find(ns);
    if (nsIt == global::g_handlers.end()) {
        exc.throw_error("Namespace not found");
        return false;
    }
    auto it = nsIt->second.find(method);
    if (it == nsIt->second.end()) {
        exc.throw_error("Method not found");
        return false;
    }
    // 2. 复制 handler 条目，离开函数后由调用方执行。
    entry = it->second;
    return true;
}

// 将 renderer 传来的参数字符串解析为按位置排列的 JSON 数组。
bool parseJsonFromParam(const std::string& params, nlohmann::json& paramsJson, 
    jsapi::ce_sdk_exception& exc) {
    // 1. 空字符串表示没有参数，保留空 JSON 值。
    bool parse_ok = true;
    if (!params.empty()) {
        try {
            paramsJson = nlohmann::json::parse(params, nullptr, true, true);
            parse_ok = paramsJson.is_array();
        } catch (const std::exception& e) {
            exc.throw_error(std::string("JSON parse error: ") + e.what());
            return false;
        }
    }
    // 2. 非数组 JSON 不能作为位置参数，统一转换为空数组。
    if (!parse_ok) {
        paramsJson = nlohmann::json::array();
    }
    return true;
}

// 将 JSON 值转换成 SDK 使用的 CE_T_* 实际类型码。
int getNJsonActualType(const nlohmann::json& v) {
    // 1. 按 nlohmann::json 的类型顺序映射到 SDK 类型码。
    if (v.is_boolean()) return jsapi::CE_T_BOOL;
    if (v.is_number_integer()) return jsapi::CE_T_INT;
    if (v.is_number_float()) return jsapi::CE_T_DOUBLE;
    if (v.is_string()) return jsapi::CE_T_STRING;
    if (v.is_array()) return jsapi::CE_T_LIST;
    if (v.is_object()) return jsapi::CE_T_JSON;
    if (v.is_null()) return jsapi::CE_T_NULL;
    // 2. 无法识别的 JSON 类型返回 -1。
    return -1;
}

// 校验实际参数是否符合注册时声明的类型。
bool checkTargetType(int actual, int type, int i, jsapi::ce_sdk_exception& exc) {
    // 1. 允许 INT 和 DOUBLE 之间的数字兼容转换。
    bool numeric_ok = (type == jsapi::CE_T_INT || type == jsapi::CE_T_DOUBLE) &&
                        (actual == jsapi::CE_T_INT || actual == jsapi::CE_T_DOUBLE);
    // 2. 其他类型必须完全匹配，否则设置异常信息。
    if (actual != type && !numeric_ok) {
        exc.throw_error("unexpect " + std::to_string(i) + " param should " +
            jsapi::trans_param_type_to_string(type) + ", actually " + jsapi::trans_param_type_to_string(actual));
        return false;
    }
    return true;
}

// 在 browser 进程完成一次 JSAPI 调用，并返回 JSON 格式的结果。
std::string handleRequest(const std::string& ns, 
    const std::string method, const std::string& params) {
    jsapi::ce_sdk_exception exc;
    auto get_throw_err = [exc]() {
        return "{\"error\":\"" + jsapi::json_escape(exc.message) + "\"}";
    };
    // 1. 查找命名空间和方法。
    common::HandlerEntry entry;
    if (!getEntry(ns, method, entry, exc)) {
        return get_throw_err();
    }

    // 2. 解析位置参数数组。
    nlohmann::json paramsJson;
    if (!parseJsonFromParam(params, paramsJson, exc)) {
        return get_throw_err();
    }
    
    // 3. 根据注册的参数类型逐个转换 JSON 值。
    std::vector<jsapi::ce_sdk_arg> argv;
    argv.reserve(entry.params.size());
    size_t value_index = 0;
    for (int i = 0; i < entry.params.size(); ++i) {
        int type = entry.params[i];
        if (type == jsapi::CE_T_CALLBACK) {
            // callback 只存在于 renderer，不传入 C++ handler 的参数列表。
            continue;
        }
        jsapi::ce_sdk_arg a;
        a.type = type;
        const nlohmann::json* v = (value_index < paramsJson.size()) 
            ? &paramsJson[value_index] : nullptr;
        if (v) {
            int actual = getNJsonActualType(*v);
            // JavaScript 的 number 同时覆盖 INT 和 DOUBLE，SDK 允许两种数字类型互转。
            if (!checkTargetType(actual, type, i, exc)) {
                break;
            }
            switch (type) {
                case jsapi::CE_T_BOOL:
                    a.b = v->get<bool>();
                    break;
                case jsapi::CE_T_INT:
                    a.i = (actual == VTYPE_INT) ? v->get<int>() : static_cast<long long>(v->get<double>());
                    break;
                case jsapi::CE_T_DOUBLE:
                    a.d = (actual == VTYPE_DOUBLE) ? v->get<double>() : static_cast<double>(v->get<int>());
                    break;
                case jsapi::CE_T_STRING:
                    a.s = v->get<std::string>();
                    break;
                case jsapi::CE_T_JSON:
                case jsapi::CE_T_LIST:
                    a.raw = v->dump();
                    break;
                default:
                    break;
            }
        }
        ++value_index;
        argv.push_back(std::move(a));
    }

    if (exc.thrown()) {
        return get_throw_err();
    }

    // 4. 构造 WPS 风格调用上下文，argv 的生命周期覆盖 handler 调用过程。
    jsapi::ce_sdk_args args;
    args.data = argv.data();
    args.count = argv.size();
    jsapi::ce_sdk_result result;
    jsapi::ce_sdk_js_env env;

    // 5. 调用业务 handler，并把异常转换成可返回给 JavaScript 的错误对象。
    try {
        entry.fn(entry.user_data, &env, args, result, exc);
    } catch (...) {
        exc.throw_error("handler threw exception");
    }
    if (exc.thrown()) {
        return get_throw_err();
    }
    // 6. 返回 handler 结果。没有显式结果时使用空对象。
    return result.json.empty() ? std::string("{}") : result.json.str();
}
}

// 处理 renderer 发来的 JSAPI 请求，并把结果发回原始 frame。
bool sdk_ipc::onRequestMessage(CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame, CefRefPtr<CefProcessMessage> message) {
    // 1. 过滤消息名称并取得参数列表。
    if (!message || message->GetName() != global::kRequestMessage) {
        return false;
    }

    CefRefPtr<CefListValue> args = message->GetArgumentList();
    if (!args) {
        return false;
    }
    // 2. 读取固定布局：请求 ID、命名空间、方法名、JSON 参数。
    int id = args->GetInt(0);
    std::string ns = args->GetString(1).ToString();
    std::string method = args->GetString(2).ToString();
    std::string params = args->GetString(3).ToString();

    // 3. 在 browser 进程执行 handler。
    std::string result = handleRequest(ns, method, params);

    // 4. 将结果封装成 response 消息并发送回 renderer。
    CefRefPtr<CefProcessMessage> response =
        CefProcessMessage::Create(global::kResponseMessage);
    response->GetArgumentList()->SetInt(0, id);
    response->GetArgumentList()->SetString(1, ns);
    response->GetArgumentList()->SetString(2, result);
    frame->SendProcessMessage(PID_RENDERER, response);
    return true;
}

// 处理 browser 返回的结果，并调用 renderer 中保存的 JavaScript callback。
bool sdk_ipc::onResponseMessage(CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame, CefRefPtr<CefProcessMessage> message){
    // 1. 过滤消息并读取请求 ID、命名空间和结果 JSON。
    if (message->GetName() != global::kResponseMessage) {
        return false;
    }

    CefRefPtr<CefListValue> args = message->GetArgumentList();
    int id = args->GetInt(0);
    std::string ns = args->GetString(1).ToString();
    std::string result = args->GetString(2).ToString();

    CefRefPtr<CefV8Context> context = frame->GetV8Context();
    if (!context) {
        return true;
    }

    // 2. 进入目标 frame 的 V8 上下文，准备访问 JavaScript 对象。
    if (!context->Enter()) {
        return true;
    }

    // 3. 按点号逐级解析多级命名空间对象。
    CefRefPtr<CefV8Value> global = context->GetGlobal();
    CefRefPtr<CefV8Value> nativeObj = global;
    std::stringstream ss(ns);
    std::string part;
    while (nativeObj && std::getline(ss, part, '.')) {
        if (part.empty()) continue;
        nativeObj = nativeObj->GetValue(CefString(part));
        if (!nativeObj || !nativeObj->IsObject()) break;
    }
    if (nativeObj && nativeObj->IsObject()) {
        // 4. 调用节点的 _resolve，通过请求 ID 找回 callback 并交付结果。
        CefRefPtr<CefV8Value> resolve = nativeObj->GetValue("_resolve");
        if (resolve && resolve->IsFunction()) {
            CefV8ValueList call_args;
            call_args.push_back(CefV8Value::CreateInt(id));
            call_args.push_back(CefV8Value::CreateString(result));
            resolve->ExecuteFunction(nullptr, call_args);
        }
    }

    context->Exit();
    return true;
}
