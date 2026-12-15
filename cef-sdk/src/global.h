#ifndef CE_SDK_GLOBAL_H
#define CE_SDK_GLOBAL_H

#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "cef_sdk/jsapi.h"
#include "util/util.h"
#include "include/cef_base.h"
#include "include/cef_app.h"
#include "include/cef_client.h"
#include "include/cef_browser.h"
#include "include/cef_frame.h"
#include "include/cef_process_message.h"

namespace global {
// browser 和 renderer 通过固定名称识别两类进程消息。
constexpr const char* const kRequestMessage = "ce_sdk_request";
constexpr const char* const kResponseMessage = "ce_sdk_response";

// 默认命名空间，以及传递命名空间和签名表的命令行开关。
constexpr const char* const kDefaultNs = "native";
constexpr const char* const kNsSwitch = "ce_sdk_ns";
constexpr const char* const kSchemaSwitch = "ce_sdk_schema";

// renderer 从命令行读到的签名表 JSON，用于生成前端参数校验代码。
inline std::string g_schema_json;
inline std::mutex g_mutex;
// browser 进程中的真实调用表。调用路径为 命名空间 -> 方法 -> handler。
inline std::map<std::string, std::map<std::string, common::HandlerEntry>> g_handlers;
// 已声明的前端节点集合。browser 在启动子进程时把它们传给 renderer。
inline std::set<std::string> g_namespaces;
// 类式注册表。CE_SDK_MODULE 在静态初始化期填充“类名 -> bind 函数”。
inline std::map<std::string, jsapi::ce_sdk_bind_fn> g_module_binders;
// 类式子模块关系。CE_JS_REGISTER_OBJ 填充“子类名 -> 父类名”，
// 配置加载时依靠它递归绑定三级、四级等节点。
inline std::map<std::string, std::string> g_submodule_parents;
// renderer 从命令行解析出的节点列表，用于生成 window 下的对象树。
inline std::vector<std::string> g_ns_list;

// 以下对象由 browser/renderer 回调共同持有。CefRefPtr 负责 CEF 对象引用计数。
inline CefRefPtr<CefApp> g_app;
inline CefRefPtr<CefClient> g_client;
inline CefRefPtr<CefBrowser> g_browser;
}

#endif /* CE_SDK_GLOBAL_H */
