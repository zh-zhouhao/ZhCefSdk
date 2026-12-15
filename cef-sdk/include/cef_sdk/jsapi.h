#ifndef CEF_SDK_JSAPI_H
#define CEF_SDK_JSAPI_H

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "cef_sdk/export.h"

// JSAPI 的参数类型、调用上下文、返回值和注册宏。
namespace jsapi {
// 参数类型标记，对应 JavaScript/JSON 中的值类型。
typedef enum {
  CE_T_INVALID = 0,
  CE_T_NULL,
  CE_T_BOOL,
  CE_T_INT,
  CE_T_DOUBLE,
  CE_T_STRING,      
  CE_T_BINARY,
  CE_T_JSON,
  CE_T_LIST,
  CE_T_CALLBACK
} ce_sdk_param_type;

typedef struct {
  const char* name;
  int type;
  int optional;
} ce_sdk_param_desc;

// optional 为 0 表示必选参数，为 1 表示可选参数。

// ---------------------------------------------------------------------------
// ABI 稳定的字符串（跨 DLL 安全，业务侧"用起来像 std::string"）。
//
// 背景：std::string 的对象布局依赖 _ITERATOR_DEBUG_LEVEL（Debug 配置多一个
// 迭代器调试代理指针 _Myproxy，使 Debug/Release 布局相差 8 字节）。若 DLL 与
// 业务 EXE 的该宏不一致，跨 DLL 传 std::string 会把 _Myres(capacity) 错当成
// _Mysize(size)，读到垃圾值并释放野指针（MSVC xmemory 断言崩溃）。
//
// 本类型只含 3 个原始字段（char* / size_t / size_t），布局与任何编译配置无关，
// 彻底消除跨 DLL 的 ABI 隐患；同时提供与 std::string 相近的成员函数与到
// std::string 的隐式转换，业务代码几乎无需改动。
// ---------------------------------------------------------------------------
class ce_sdk_string {
public:
    // 构造空字符串。
    ce_sdk_string() noexcept = default;

    // 从 C 字符串、带长度字符串或 std::string 构造字符串。
    ce_sdk_string(const char* s) { assign(s, s ? std::strlen(s) : 0); }
    ce_sdk_string(const char* s, size_t n) { assign(s, n); }
    ce_sdk_string(const std::string& s) { assign(s.data(), s.size()); }
    ce_sdk_string(const ce_sdk_string& o) { assign(o._ptr, o._size); }
    ce_sdk_string(ce_sdk_string&& o) noexcept { _take(static_cast<ce_sdk_string&&>(o)); }

    ~ce_sdk_string() { clear(); }

    // 将 C 字符串赋值给当前对象。
    ce_sdk_string& operator=(const char* s) {
        if (s == _ptr) return *this;
        assign(s, s ? std::strlen(s) : 0);
        return *this;
    }
    // 将 std::string 赋值给当前对象。
    ce_sdk_string& operator=(const std::string& s) {
        assign(s.data(), s.size());
        return *this;
    }
    // 复制另一个 SDK 字符串。
    ce_sdk_string& operator=(const ce_sdk_string& o) {
        if (this != &o) assign(o._ptr, o._size);
        return *this;
    }
    // 移动另一个 SDK 字符串的缓冲区。
    ce_sdk_string& operator=(ce_sdk_string&& o) noexcept {
        if (this != &o) {
            clear();
            _take(static_cast<ce_sdk_string&&>(o));
        }
        return *this;
    }

    // 返回以 '\0' 结尾的只读字符指针。
    const char* c_str() const noexcept { return _ptr ? _ptr : ""; }

    // 返回字符串数据指针。
    const char* data()  const noexcept { return c_str(); }

    // 返回字符串长度。
    size_t size()       const noexcept { return _size; }

    // 返回字符串长度，名称与 std::string 保持一致。
    size_t length()     const noexcept { return _size; }

    // 判断字符串是否为空。
    bool   empty()      const noexcept { return _size == 0; }

    // 转换为 std::string，方便业务代码继续使用标准字符串。
    std::string str() const { return std::string(_ptr ? _ptr : "", _size); }
    operator std::string() const { return str(); }

    // 追加 C 字符串、字符、std::string 或另一个 SDK 字符串。
    ce_sdk_string& operator+=(const char* s) { return append(s, s ? std::strlen(s) : 0); }
    ce_sdk_string& operator+=(char c) { return append(&c, 1); }
    ce_sdk_string& operator+=(const std::string& s) { return append(s.data(), s.size()); }
    ce_sdk_string& operator+=(const ce_sdk_string& s) { return append(s._ptr, s._size); }

    // 追加以 '\0' 结尾的 C 字符串。
    ce_sdk_string& append(const char* s) { return append(s, s ? std::strlen(s) : 0); }

    // 追加指定长度的字符序列。
    ce_sdk_string& append(const char* s, size_t n) {
        // 1. 处理空追加请求。
        if (n == 0) return *this;
        // 2. 处理源数据位于自身缓冲区的重叠情况。
        if (_ptr && s && s >= _ptr && s <= _ptr + _size) {
            std::string tmp(s, n);
            return append(tmp.data(), tmp.size());
        }
        // 3. 扩容并复制新数据。
        _grow(_size + n);
        std::memcpy(_ptr + _size, s, n);
        _size += n;
        _ptr[_size] = '\0';
        return *this;
    }

    // 用指定长度的字符序列替换当前内容。
    ce_sdk_string& assign(const char* s, size_t n) {
        // 1. 处理源数据与当前缓冲区重叠的情况。
        if (s && _ptr && s >= _ptr && s <= _ptr + _size) {
            std::string tmp(s, n);
            return assign(tmp.data(), tmp.size());
        }
        // 2. 确保目标缓冲区足够大并复制新内容。
        _grow(n);
        if (n && s) std::memcpy(_ptr, s, n);
        _size = n;
        if (_ptr) _ptr[_size] = '\0';
        return *this;
    }

    // 清空字符串并释放当前缓冲区。
    void clear() noexcept {
        // 1. 释放字符缓冲区。
        delete[] _ptr;
        // 2. 重置对象状态。
        _ptr = nullptr;
        _size = 0;
        _cap = 0;
    }

    // 预留至少 n 个字符的容量。
    void reserve(size_t n) {
        // 1. 容量足够时无需重新分配。
        if (n > _cap) {
            // 2. 计算新的容量并分配缓冲区。
            size_t nc = _cap ? _cap : 16;
            while (nc < n) nc *= 2;
            char* p = new char[nc + 1];
            // 3. 复制旧内容并替换旧缓冲区。
            if (_ptr) {
                std::memcpy(p, _ptr, _size);
                p[_size] = '\0';
                delete[] _ptr;
            }
            _ptr = p;
            _cap = nc;
        }
    }

    // 交换两个字符串的内部缓冲区。
    void swap(ce_sdk_string& o) noexcept {
        // 1. 交换指针、长度和容量。
        std::swap(_ptr, o._ptr);
        std::swap(_size, o._size);
        std::swap(_cap, o._cap);
    }

private:
    char*  _ptr  = nullptr;
    size_t _size = 0;
    size_t _cap  = 0;

    // 接管另一个对象的内部缓冲区，仅供移动操作使用。
    void _take(ce_sdk_string&& o) noexcept {
        // 1. 转移资源所有权并清空源对象。
        _ptr = o._ptr; _size = o._size; _cap = o._cap;
        o._ptr = nullptr; o._size = 0; o._cap = 0;
    }

    // 扩容到能够容纳 need 个字符的容量，仅供内部写入使用。
    void _grow(size_t need) {
        // 1. 仅在容量不足时申请更大缓冲区。
        if (need > _cap) reserve(need);
    }
};

// ---------------------------------------------------------------------------
// 辅助函数（内联，业务模块与 SDK 各自实例化，跨 DLL 安全）
// ---------------------------------------------------------------------------
// 将字符串中的 JSON 特殊字符转义。
inline std::string json_escape(const std::string& s) {
    // 1. 遍历输入字符并生成转义结果。
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    int n = snprintf(buf, sizeof(buf), "\\u%04x",
                                     static_cast<unsigned char>(c));
                    out.append(buf, n);
                } else {
                    out += c;
                }
        }
    }
    return out;
}

// 将 double 转换为紧凑的文本表示。
inline std::string double_to_string(double v) {
    // 1. 使用 std::to_chars 进行格式化。
    char buf[64];
    auto [p, ec] = std::to_chars(buf, buf + sizeof(buf), v,
                                 std::chars_format::general);
    return std::string(buf, p);
}

// 将注册宏中的参数类型名称转换为 CE_T_* 类型码。
inline int trans_param_type_from_string(std::string_view t) {
    // 1. 查找类型名称映射表。
    static const std::unordered_map<std::string_view, int> m = {
        {"_NULL", static_cast<int>(CE_T_NULL)},
        {"BOOL", static_cast<int>(CE_T_BOOL)},
        {"INT", static_cast<int>(CE_T_INT)},
        {"DOUBLE", static_cast<int>(CE_T_DOUBLE)},
        {"STR", static_cast<int>(CE_T_STRING)},
        {"BINARY", static_cast<int>(CE_T_BINARY)},
        {"JSON", static_cast<int>(CE_T_JSON)},
        {"LIST", static_cast<int>(CE_T_LIST)},
        {"_CALLBACK", static_cast<int>(CE_T_CALLBACK)}
    };
    auto it = m.find(t);
    if (it == m.end()) {
        throw std::runtime_error("unhandle register func param");
    }
    return it->second;
}

// 将 CE_T_* 类型码转换为错误信息使用的类型名称。
inline std::string trans_param_type_to_string(int type) {
    // 1. 根据类型码选择名称。
    switch (type) {
    case CE_T_NULL: return "null";
    case CE_T_BOOL: return "bool";
    case CE_T_INT: return "int";
    case CE_T_DOUBLE: return "double";
    case CE_T_STRING: return "string";
    case CE_T_BINARY: return "binary";
    case CE_T_JSON: return "json";
    case CE_T_LIST: return "list";
    case CE_T_CALLBACK: return "callback";
    }
    return "invalid";
}

// 将形如 STR|JSON|_CALLBACK 的注册描述转换为类型数组。
inline bool convert_reg_param_to_type(int count, const char* types, std::vector<int>& out) {
    // 1. 校验数量和描述字符串。
    if (count == 0) {
        return true;
    }
    if (!types) {
        return false;
    }
    // 2. 清理空白并按分隔符拆分类型名称。
    std::string s(types);
    s.erase(std::remove_if(s.begin(), s.end(), ::isspace), s.end());
    if (std::count(s.begin(), s.end(), '|') + 1 != count) {
        return false;
    }
    out.clear();
    std::stringstream ss(s);
    std::string item;
    // 3. 转换每一项并检查数量。
    while (std::getline(ss, item, '|')) {
        out.push_back(trans_param_type_from_string(item));
    }
    return out.size() == count;
}

// JavaScript 环境句柄，预留给后续的上下文扩展能力。
struct ce_sdk_js_env {};

// 单个参数值。标量字段按 type 取用，JSON 对象和数组保存在 raw 中。
struct ce_sdk_arg {
    int type = CE_T_NULL;
    bool b = false;
    long long i = 0;
    double d = 0.0;
    // CE_T_STRING 的字符串值。
    ce_sdk_string s;
    // CE_T_JSON 和 CE_T_LIST 的原始 JSON。
    ce_sdk_string raw;
};

// 参数列表，按注册顺序通过下标访问。
struct ce_sdk_args {
    // 用裸指针 + 长度代替 std::vector*：vector 布局同样依赖 _ITERATOR_DEBUG_LEVEL，
    // 裸指针 + size_t 则完全固定，跨 DLL 安全。
    const ce_sdk_arg* data  = nullptr;
    size_t            count = 0;

    // 返回参数数量。
    size_t size() const { return count; }

    // 按下标返回参数，越界时返回空参数。
    const ce_sdk_arg& operator[](size_t i) const {
        static const ce_sdk_arg empty;
        return (data && i < count) ? data[i] : empty;
    }

    // 返回指定参数的类型码。
    int        type(size_t i)    const { return (*this)[i].type; }

    // 读取布尔参数。
    bool       boolean(size_t i) const { return (*this)[i].b; }

    // 读取整数参数。
    long long  integer(size_t i) const { return (*this)[i].i; }

    // 读取浮点参数。
    double     number(size_t i)  const { return (*this)[i].d; }

    // 读取字符串参数。
    const ce_sdk_string& string(size_t i) const { return (*this)[i].s; }

    // 读取 JSON 对象或数组的原始文本。
    const ce_sdk_string& raw(size_t i)    const { return (*this)[i].raw; }
};

struct ce_sdk_result;

// 返回值对象构建器，支持链式追加键值对。
struct ce_sdk_object {
    ce_sdk_result* result = nullptr;
    ce_sdk_string json = "{";
    bool first = true;

    ce_sdk_object() = default;
    ce_sdk_object(ce_sdk_object&& o) noexcept;
    ce_sdk_object(const ce_sdk_object&) = delete;
    ce_sdk_object& operator=(const ce_sdk_object&) = delete;

    ~ce_sdk_object();

    // 提交当前 JSON 对象到所属的 ce_sdk_result。
    void commit();

    // 根据当前对象状态追加逗号。
    void add_comma();

    // 追加经过 JSON 语法处理的对象键。
    void add_key(const char* key);

    // 写入 C 字符串值。
    ce_sdk_object& set(const char* key, const char* value);

    // 写入 std::string 值。
    ce_sdk_object& set(const char* key, const std::string& value);

    // 写入 long long 值。
    ce_sdk_object& set(const char* key, long long value);

    // 写入 int 值。
    ce_sdk_object& set(const char* key, int value);

    // 写入 double 值。
    ce_sdk_object& set(const char* key, double value);

    // 写入 bool 值。
    ce_sdk_object& set(const char* key, bool value);

    // 直接插入一段原始 JSON，用于嵌套对象或数组。
    ce_sdk_object& set_raw(const char* key, const std::string& raw_json);

    // 显式提交对象并返回所属结果对象。
    ce_sdk_result& done();
};

// JSAPI 方法的返回值容器，由 SDK 负责保存 JSON 文本。
struct ce_sdk_result {
    ce_sdk_string json;

    // 设置 null、布尔、整数、浮点或字符串结果。
    void set_null() { json = "null"; }
    void set(bool v) { json = v ? "true" : "false"; }
    void set(int v) { json = std::to_string(v); }
    void set(long long v) { json = std::to_string(v); }
    void set(double v) { json = double_to_string(v); }
    void set(const char* v) { json = "\""; json += json_escape(v); json += "\""; }
    void set(const std::string& v) { set(v.c_str()); }
    // 设置一段已经完成序列化的 JSON。
    void set_raw(const std::string& raw_json) { json = raw_json; }

    // 创建一个对象构建器。
    ce_sdk_object object();
};

// ce_sdk_object 的内联实现。
// 放在 ce_sdk_result 定义之后，便于访问 result->json。
// 移动对象构建器的结果关联关系。
inline ce_sdk_object::ce_sdk_object(ce_sdk_object&& o) noexcept
    : result(o.result), json(std::move(o.json)), first(o.first) {
    o.result = nullptr;
}
// 在临时对象销毁时自动提交结果。
inline ce_sdk_object::~ce_sdk_object() { commit(); }

// 将对象 JSON 写入所属结果，并释放提交关系。
inline void ce_sdk_object::commit() {
    // 1. 确认对象仍然关联结果容器。
    if (result) {
        // 2. 补齐对象结尾并转移 JSON 文本。
        result->json = std::move(json);
        result->json += "}";
        result = nullptr;
    }
}
// 根据是否已经写入字段决定是否追加逗号。
inline void ce_sdk_object::add_comma() {
    if (!first) json += ",";
    first = false;
}
// 追加 JSON 对象键的引号和冒号。
inline void ce_sdk_object::add_key(const char* key) {
    json += "\"";
    json += key;
    json += "\":";
}
// 写入 C 字符串字段。
inline ce_sdk_object& ce_sdk_object::set(const char* key, const char* value) {
    add_comma(); add_key(key);
    json += "\""; json += json_escape(value); json += "\"";
    return *this;
}
// 写入 std::string 字段。
inline ce_sdk_object& ce_sdk_object::set(const char* key, const std::string& value) {
    return set(key, value.c_str());
}
// 写入 long long 字段。
inline ce_sdk_object& ce_sdk_object::set(const char* key, long long value) {
    add_comma(); add_key(key); json += std::to_string(value); return *this;
}
// 写入 int 字段。
inline ce_sdk_object& ce_sdk_object::set(const char* key, int value) {
    return set(key, static_cast<long long>(value));
}
// 写入 double 字段。
inline ce_sdk_object& ce_sdk_object::set(const char* key, double value) {
    add_comma(); add_key(key); json += double_to_string(value); return *this;
}
// 写入 bool 字段。
inline ce_sdk_object& ce_sdk_object::set(const char* key, bool value) {
    add_comma(); add_key(key); json += (value ? "true" : "false"); return *this;
}
// 写入原始 JSON 字段。
inline ce_sdk_object& ce_sdk_object::set_raw(const char* key, const std::string& raw_json) {
    add_comma(); add_key(key); json += raw_json; return *this;
}
// 显式提交对象并返回所属结果。
inline ce_sdk_result& ce_sdk_object::done() {
    // 1. 保存结果指针。
    ce_sdk_result* r = result;
    // 2. 提交对象并返回结果。
    commit();
    return *r;
}
// 创建关联当前结果的对象构建器。
inline ce_sdk_object ce_sdk_result::object() {
    ce_sdk_object o;
    o.result = this;
    return o;
}

// JSAPI 方法的异常容器。业务方法通过 throw_error 返回错误信息。
struct ce_sdk_exception {
    ce_sdk_string message;

    // 设置 C 字符串错误信息。
    void throw_error(const char* msg) { message = msg ? msg : ""; }

    // 设置 std::string 错误信息。
    void throw_error(const std::string& msg) { message = msg; }

    // 判断当前是否已经设置异常。
    bool thrown() const { return !message.empty(); }
};

// JSAPI 方法处理函数签名。
// handler 在 browser 进程的 UI 线程执行，业务方法不应进行长时间阻塞操作。
typedef void (*ce_sdk_handler_fn)(void* pThis,
                                  ce_sdk_js_env* jsEnv,
                                  const ce_sdk_args& argList,
                                  ce_sdk_result& retVal,
                                  ce_sdk_exception& jsException);

// 模块绑定函数，将某个类的所有方法绑定到命名空间 ns。
using ce_sdk_bind_fn = void (*)(const char* ns);

// 方法登记函数，由 CE_JS_REGISTER_FUNC 的静态注册器调用。
using ce_sdk_method_reg_fn = bool (*)(const char* name, ce_sdk_handler_fn fn,
                                      int count, const char* types);

}  // namespace jsapi

extern "C" {

// 以下函数由头文件注册宏调用，业务代码通常不需要直接调用。
// 注册带参数类型的 JSAPI 方法。
CE_SDK_API int ce_sdk_register_method(const char* ns,
                                      const char* method,
                                      int param_count,
                                      const int* types,
                                      jsapi::ce_sdk_handler_fn fn,
                                      void* user_data);
// 登记一个类式模块的绑定函数。
CE_SDK_API void ce_sdk_register_module(const char* name,
                                       jsapi::ce_sdk_bind_fn bind);

// 登记一个类式子模块与父模块的关系。
CE_SDK_API void ce_sdk_register_submodule(const char* parent_class,
                                          const char* child_class);

}  // extern "C"

namespace jsapi {

template <size_t N>
// 将详细参数描述转换为类型数组并登记方法。
inline int register_descriptor_method(const char* ns,
                                      const char* method,
                                      const ce_sdk_param_desc (&params)[N],
                                      bool has_callback,
                                      ce_sdk_handler_fn fn,
                                      void* user_data) {
    // 1. 准备类型数组，并为 callback 预留位置。
    std::vector<int> types;
    types.reserve(N + (has_callback ? 1U : 0U));
    // 2. 复制业务参数类型。
    for (const auto& param : params) {
        types.push_back(param.type);
    }
    // 3. 追加 callback 类型并调用底层登记接口。
    if (has_callback) {
        types.push_back(CE_T_CALLBACK);
    }
    return ::ce_sdk_register_method(ns,
                                    method,
                                    static_cast<int>(types.size()),
                                    types.empty() ? nullptr : types.data(),
                                    fn,
                                    user_data);
}

// CE_SDK_MODULE 使用的静态模块登记器。
struct ce_sdk_module_registrar {
    // 记录类名，并把绑定函数加入全局模块表。
    ce_sdk_module_registrar(const char* name,
                            ce_sdk_bind_fn fn,
                            const char** class_name_slot) {
        if (class_name_slot) {
            *class_name_slot = name;
        }
        ::ce_sdk_register_module(name, fn);
    }
};

struct ce_sdk_method_registrar {
    // 立即调用注册函数，将方法加入当前类的方法表。
    ce_sdk_method_registrar(const char* name,
                            ce_sdk_handler_fn fn,
                            int count,
                            const char* types,
                            ce_sdk_method_reg_fn reg) {
        reg(name, fn, count, types);
    }
};

template <typename T>
class ce_sdk_module {
public:
    // 创建一个空模块基类实例。
    ce_sdk_module() = default;

    // 类名等于默认子节点名，由 CE_SDK_MODULE 在静态初始化期写入。
    static inline const char* s_class_name = nullptr;

    // 将当前类的所有已注册方法绑定到命名空间 ns。
    static void bind_to(const char* ns) {
        // 1. 遍历当前模板实例的方法表。
        for (const auto& m : methods()) {
            ::ce_sdk_register_method(ns, m.name,
                static_cast<int>(m.types.size()), m.types.empty() ? nullptr : m.types.data(),
                m.fn, nullptr);
        }
    }

protected:
    struct Method {
        const char* name = nullptr;
        ce_sdk_handler_fn fn;
        std::vector<int> types;
    };

    // 返回当前模板实例独立的方法表。
    static std::vector<Method>& methods() {
        static std::vector<Method> v;
        return v;
    }

    // 将一个方法和其参数类型加入当前模板实例的方法表。
    static bool register_method(const char* name, ce_sdk_handler_fn fn, int count,
                                const char* types) {
        // 1. 将注册宏中的类型文本转换为类型数组。
        std::vector<int> out;
        if (!convert_reg_param_to_type(count, types, out)) {
            throw std::runtime_error("convert register param to type fail");
        }
        // 2. 保存方法名、函数指针和参数类型。
        methods().push_back(Method{name, fn, out});
        return true;
    }
};
}

// 创建一个必选参数描述。
#define CE_SDK_PARAM(name, type) \
  { name, type, 0 }

// 创建一个可选参数描述。
#define CE_SDK_PARAM_OPT(name, type) \
  { name, type, 1 }

// 使用详细参数描述登记一个方法。
#define CE_SDK_REGISTER(ns, method, has_cb, ...)                        \
    static const ::jsapi::ce_sdk_param_desc method##_params[] = { __VA_ARGS__ }; \
    static void method##_register(void) {                               \
        ::jsapi::register_descriptor_method((ns), (#method),            \
            method##_params, (has_cb),                                  \
            (::jsapi::ce_sdk_handler_fn)&method, nullptr);              \
    }

// 声明类名 + 自注册（放在类 public 区，一个类只写一次）。
// 同时把类名写入 ce_sdk_module<T>::s_class_name（节点名 = 类名），供子节点级联使用。
#define CE_SDK_MODULE(Name)                                     \
    static inline const ::jsapi::ce_sdk_module_registrar ce_module_reg = \
        ::jsapi::ce_sdk_module_registrar(#Name, &bind_to, &s_class_name)

// 使用参数类型文本登记一个方法。
// 宏必须放在方法实现之后，因为它需要取得方法地址。
#define CE_SDK_METHOD(method, has_cb, ...)                                    \
    static inline const ::jsapi::ce_sdk_param_desc method##_params[] = { __VA_ARGS__ };\
    static inline const ::jsapi::ce_sdk_method_registrar method##_reg =       \
        ::jsapi::ce_sdk_method_registrar(#method, (::jsapi::ce_sdk_handler_fn)&method, (has_cb),\
            (int)(sizeof(method##_params) / sizeof(method##_params[0])),      \
            method##_params, &register_method)

// 使用 STR、INT、DOUBLE 等类型标记登记一个方法。
#define CE_JS_REGISTER_FUNC(method, param_count, types) \
    static inline const ::jsapi::ce_sdk_method_registrar method##_reg =       \
        ::jsapi::ce_sdk_method_registrar(#method, (::jsapi::ce_sdk_handler_fn)&method, \
            (param_count), #types, &register_method)

// 在父类中声明一个子节点类，并建立父类到子类的关系。
// 子节点最终挂到 window.<父类完整路径>.<子类类名>。
#define CE_JS_REGISTER_OBJ(childClass, param_count, type) \
    static inline const bool childClass##_obj_reg = \
        (::ce_sdk_register_submodule(s_class_name, #childClass), true)
            

// 标记暂时不用的回调参数，避免编译器产生未使用警告。
#define CE_SDK_UNUSED(...) ((void)(__VA_ARGS__))

#endif /* CEF_SDK_JSAPI_H */
