#include "util.h"
#include "global.h"
#include "third_party/nlohmann/json.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shellapi.h>
#include <fstream>
#include <sstream>
#include <functional>

// 通用工具实现。这里的函数被 browser 初始化、配置加载和 renderer 的 V8
// 扩展生成共同使用，尽量只处理文件、路径、命令行和代码生成，不承载业务逻辑。

// 读取整个文本文件，失败时抛出 std::runtime_error。
std::string common::readFile(const std::string& path) {
    // 1. 打开文件。
    std::ifstream ifs(path);
    if (!ifs) {
        throw std::runtime_error("无法打开文件: " + path);
    }
    // 2. 将文件内容读入内存并返回。
    std::stringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

// 把已注册方法的参数类型序列化成 renderer 使用的签名 JSON。
// 调用方必须先持有 global::g_mutex。
std::string common::buildSchemaJsonLocked() {
    // 1. 遍历命名空间和方法表。
    std::string s = "{";
    bool first_ns = true;
    for (const auto& [ns, methods] : global::g_handlers) {
        if (!first_ns) s += ",";
        first_ns = false;
        s += "\"" + ns + "\":{";
        bool first_method = true;
        for (const auto& [method, entry] : methods) {
            if (!first_method) s += ",";
            first_method = false;
            s += "\"" + method + "\":{\"p\":[";
            for (size_t i = 0; i < entry.params.size(); ++i) {
                if (i) s += ",";
                s += std::to_string(entry.params[i]);
            }
            s += "]}";
        }
        s += "}";
    }
    // 2. 完成 JSON 根对象并返回。
    s += "}";
    return s;
}

// 获取当前 EXE 所在目录的窄字符路径。
std::string common::getExeDirA() {
    // 1. 获取当前模块的完整路径。
    char path[MAX_PATH] = {0};
    GetModuleFileNameA(GetModuleHandleW(nullptr), path, MAX_PATH);
    std::string dir(path);
    // 2. 删除文件名，只保留目录部分。
    size_t pos = dir.find_last_of("\\/");
    if (pos != std::string::npos) {
        dir.resize(pos);
    }
    return dir;
}

// 获取当前 EXE 所在目录的宽字符路径。
std::wstring common::getExeDir() {
    // 1. 获取当前模块的完整路径。
    wchar_t path[MAX_PATH] = {0};
    GetModuleFileNameW(GetModuleHandleW(nullptr), path, MAX_PATH);
    std::wstring dir(path);
    // 2. 删除文件名，只保留目录部分。
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) {
        dir.resize(pos);
    }
    return dir;
}

// 获取当前 EXE 的基础名，用于匹配 jsapi.config.json 的顶层模块名。
std::string common::getModuleBaseNameA() {
    // 1. 获取完整路径并去掉目录。
    char path[MAX_PATH] = {0};
    GetModuleFileNameA(GetModuleHandleW(nullptr), path, MAX_PATH);
    std::string full(path);
    size_t slash = full.find_last_of("\\/");
    std::string fname = (slash == std::string::npos) ? full : full.substr(slash + 1);
    // 2. 去掉扩展名并返回基础名。
    size_t dot = fname.find_last_of('.');
    if (dot != std::string::npos) {
        fname = fname.substr(0, dot);
    }
    return fname;
}

// 从 Windows 命令行读取 --name=value 形式的 UTF-8 值。
std::string common::getCmdSwitchValue(const char* name) {
    // 1. 解析当前进程的宽字符命令行。
    int argc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!wargv) return std::string();

    std::wstring prefix = L"--";
    prefix += std::wstring(name, name + strlen(name));
    prefix += L"=";

    // 2. 查找指定开关并将值转换为 UTF-8。
    std::string result;
    for (int i = 0; i < argc; i++) {
        std::wstring arg = wargv[i];
        if (arg.compare(0, prefix.size(), prefix) == 0) {
            std::wstring value = arg.substr(prefix.size());
            int len = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), (int)value.size(),
                                          nullptr, 0, nullptr, nullptr);
            result.resize(len);
            WideCharToMultiByte(CP_UTF8, 0, value.c_str(), (int)value.size(),
                                &result[0], len, nullptr, nullptr);
            break;
        }
    }
    LocalFree(wargv);
    return result;
}

// 将逗号分隔的命名空间字符串拆分，并去除每项首尾空白。
std::vector<std::string> common::splitNs(const std::string& s) {
    // 1. 按逗号逐项读取配置值。
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ',')) {
        size_t b = item.find_first_not_of(" \t\r\n");
        size_t e = item.find_last_not_of(" \t\r\n");
        if (b == std::string::npos) continue;
        out.push_back(item.substr(b, e - b + 1));
    }
    return out;
}

// 生成 renderer 中执行的 V8 扩展源码和 JSAPI 对象树。
std::string jsapi::getRegisterExtensionsCode() {
    // 1. 准备代码缓冲区和 browser 传来的方法签名表。
    std::string code;

    std::string schemaJson = global::g_schema_json.empty() ? "{}" : global::g_schema_json;
    code += "var __ceSchema = " + schemaJson + ";\n";
    code += R"JS(
// Validate a single arg by type code (positional, no key).
function __ceCheckType(t, v) {
  if (v === undefined || v === null) {
    return '\u7f3a\u5c11\u53c2\u6570';
  }
  switch (t) {
    case 2: if (typeof v !== 'boolean') return '\u5e94\u4e3a bool'; break;
    case 3: if (typeof v !== 'number' || !Number.isInteger(v)) return '\u5e94\u4e3a int'; break;
    case 4: if (typeof v !== 'number') return '\u5e94\u4e3a double'; break;
    case 5: if (typeof v !== 'string') return '\u5e94\u4e3a string'; break;
    case 7: if (typeof v !== 'object' || v === null || Array.isArray(v)) return '\u5e94\u4e3a object'; break;
    case 8: if (!Array.isArray(v)) return '\u5e94\u4e3a array'; break;
    case 9: if (typeof v !== 'function') return '\u5e94\u4e3a callback'; break;
  }
  return null;
}
)JS";
    code += "\n";

    // 2. 解析签名表，后续用它构建多级命名空间树。
    nlohmann::json schema;
    if (!global::g_schema_json.empty()) {
        try {
            schema = nlohmann::json::parse(global::g_schema_json, nullptr, true, true);
        } catch (...) {
            throw std::runtime_error("[cef_sdk] registerExtensions: schema JSON parse failed");
        }
    }
    // 3. 构建多级命名空间节点树。
    struct JsNode {
        std::map<std::string, JsNode> children;
        // 当前节点下的方法名，保持注册顺序。
        std::vector<std::string> methods;
    };
    JsNode root;

    // 按点号路径查找或创建节点，例如 bbb.sub.deep。
    auto nodeAt = [&root](const std::string& path) -> JsNode* {
        // 1. 从根节点开始遍历路径。
        JsNode* cur = &root;
        std::stringstream ss(path);
        std::string part;
        // 2. 逐段创建缺失节点，并返回叶子节点。
        while (std::getline(ss, part, '.')) {
            if (!part.empty()) cur = &cur->children[part];
        }
        return cur;
    };

    // 4. 从命令行节点列表创建空节点，保证无方法的节点也能出现在 window 上。
    for (const auto& p : global::g_ns_list) nodeAt(p);

    // 5. 从 schema 把已注册方法挂到对应叶子节点。
    if (schema.is_object()) {
        for (auto it = schema.begin(); it != schema.end(); ++it) {
            // 当前键是完整路径，例如 bbb.sub。
            JsNode* cur = nodeAt(it.key());
            const auto& nsObj = it.value();
            if (!nsObj.is_object()) continue;
            for (auto mit = nsObj.begin(); mit != nsObj.end(); ++mit) {
                cur->methods.push_back(mit.key());
            }
        }
    }
    // 6. 没有任何注册信息时创建默认节点，保证通用 invoke 仍然可用。
    if (root.children.empty()) {
        root.children[global::kDefaultNs];
    }

    // 7. 为具体方法生成参数校验、callback 保存和请求发送代码。
    auto emitMethod = [&code](const std::string& path, const std::string& m) {
        // 1. 生成方法入口和请求 ID。
        code += path + "." + m + " = function() {\n";
        code += "    native function sendRequest();\n";
        code += "    var id = " + path + "._nextId++;\n";
        code += "    var sig = __ceSchema[\"" + path + "\"] && __ceSchema[\"" + path + "\"][\"" + m + "\"];\n";
        code += "    var types = (sig && sig.p) ? sig.p : [];\n";
        code += "    var hasCb = types.length > 0 && types[types.length - 1] === 9;\n";
        code += "    var nArgs = hasCb ? types.length - 1 : types.length;\n";
        code += "    var args = Array.prototype.slice.call(arguments);\n";
        code += "    var callback = null;\n";
        code += "    if (hasCb) {\n";
        code += "        callback = args[args.length - 1];\n";
        code += "        args = args.slice(0, args.length - 1);\n";
        code += "    }\n";
        // 2. 生成参数校验和 callback 检查。
        code += "    for (var i = 0; i < nArgs; i++) {\n";
        code += "        var err = __ceCheckType(types[i], args[i]);\n";
        code += "        if (err) {\n";
        code += "            err = '\\u53c2\\u6570 ' + (i + 1) + ' ' + err;\n";
        code += "            if (typeof callback === 'function') callback({error: err}); else console.error(err); return;\n";
        code += "        }\n";
        code += "    }\n";
        code += "    if (hasCb && typeof callback !== 'function') { console.error('\\u65b9\\u6cd5 " + m + " \\u9700\\u8981\\u56de\\u8c03\\u51fd\\u6570'); return; }\n";
        // 3. 生成 callback 保存和跨进程请求发送代码。
        code += "    if (typeof callback === 'function') " + path + "._callbacks[id] = callback;\n";
        code += "    sendRequest(id, \"" + path + "\", \"" + m + "\", JSON.stringify(args));\n";
        code += "};\n";
    };

    // 8. 为每个节点生成 invoke、_resolve、回调表和请求 ID 计数器。
    auto emitInfra = [&code](const std::string& path) {
        // 1. 生成通用 invoke 入口。
        code += path + ".invoke = function(method) {\n";
        code += "    native function sendRequest();\n";
        code += "    var id = " + path + "._nextId++;\n";
        code += "    var args = Array.prototype.slice.call(arguments, 1);\n";
        code += "    var callback = (args.length && typeof args[args.length - 1] === 'function') ? args.pop() : null;\n";
        code += "    if (typeof callback === 'function') " + path + "._callbacks[id] = callback;\n";
        code += "    sendRequest(id, \"" + path + "\", method, JSON.stringify(args));\n";
        code += "};\n";
        // 2. 生成按请求 ID 分发结果的 _resolve 函数。
        code += path + "._resolve = function(id, resultJson) {\n";
        code += "    var cb = " + path + "._callbacks[id];\n";
        code += "    if (cb) {\n";
        code += "        delete " + path + "._callbacks[id];\n";
        code += "        try { cb(JSON.parse(resultJson)); } catch (e) { cb(resultJson); }\n";
        code += "    }\n";
        code += "};\n";
    };

    // 9. 递归生成节点、子节点和节点级基础设施。
    std::function<void(const JsNode&, const std::string&)> emitNode;
    emitNode = [&](const JsNode& node, const std::string& path) {
        // 1. 生成当前节点的方法。
        for (const auto& m : node.methods) {
            emitMethod(path, m);
        }
        // 2. 生成子节点并递归处理其内容。
        for (const auto& kv : node.children) {
            std::string childPath = path + "." + kv.first;
            code += childPath + " = {};\n";
            code += childPath + "._callbacks = {};\n";
            code += childPath + "._nextId = 1;\n";
            emitNode(kv.second, childPath);
        }
        // 3. 生成当前节点的通用基础设施。
        emitInfra(path);
    };

    // 10. 声明顶层节点并开始递归生成 JavaScript。
    for (const auto& kv : root.children) {
        code += "var " + kv.first + " = {};\n";
        code += kv.first + "._callbacks = {};\n";
        code += kv.first + "._nextId = 1;\n";
        emitNode(kv.second, kv.first);
    }
    return code;
}

