#ifndef CE_SDK_UTIL_H
#define CE_SDK_UTIL_H

#include "cef_sdk/jsapi.h"

namespace common {
// 一个已注册 JSAPI 方法的完整描述。params 中保存参数类型以及最后的 callback 标记。
struct HandlerEntry {
    jsapi::ce_sdk_handler_fn fn = nullptr;
    void* user_data = nullptr;
    std::vector<int> params;
};

// 读取文本文件，失败时抛出 std::runtime_error。
std::string readFile(const std::string& path);
// 调用方必须先持有 global::g_mutex，生成 renderer 使用的 JSAPI 签名 JSON。
std::string buildSchemaJsonLocked();
// 获取当前 EXE 所在目录的窄字符路径。
std::string getExeDirA();

// 获取当前 EXE 所在目录的宽字符路径。
std::wstring getExeDir();
// 获取当前模块基础名，去掉路径和扩展名，用于匹配配置文件顶层键。
std::string getModuleBaseNameA();
// 将逗号分隔的命名空间字符串拆分并去除首尾空白。
std::vector<std::string> splitNs(const std::string& s);
// 从 Windows 命令行读取 --name=value 形式的 UTF-8 值。
std::string getCmdSwitchValue(const char* name);
}

namespace jsapi {
// 生成 V8 扩展源码。源码包含 native.sendRequest、命名空间对象、参数校验和回调分发。
std::string getRegisterExtensionsCode();
}

#endif /* CE_SDK_UTIL_H */
