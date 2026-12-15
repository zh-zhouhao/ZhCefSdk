# cef_sdk

`cef_sdk` 将 CEF 浏览器、进程模型和 JS ↔ C++ 桥接封装为 Windows x64 DLL。
工程使用 `CMakePresets.json` 统一配置、编译和安装，Debug/Release 可以分别构建，
也可以一次生成包含双配置的 vcpkg 风格包目录。

## 环境要求

- Windows x64
- Visual Studio 2022，安装“使用 C++ 的桌面开发”和 Windows SDK
- CMake 3.25 或更高版本
- 同级目录中的 CEF 发行包：
  `cef_binary_120.1.10+g3ce3184+chromium-120.0.6099.129_windows64`

默认目录关系：

```text
workspace/
├─ cef_binary_120.1.10+g3ce3184+chromium-120.0.6099.129_windows64/
└─ cef-sdk/
```

CEF 不在默认位置时，可在配置命令中覆盖：

```powershell
cmake --preset windows-x64 -DCEF_ROOT=D:/third_party/cef_binary_windows64
```

## 工程结构

```text
cef-sdk/
├─ CMakeLists.txt
├─ CMakePresets.json
├─ cmake/
│  ├─ cef_sdkConfig.cmake.in
│  └─ usage
├─ include/
│  ├─ cef_sdk.h              # 旧 include 方式的兼容入口
│  └─ cef_sdk/
│     ├─ cef_sdk.h           # 推荐公共入口
│     ├─ export.h
│     └─ jsapi.h
├─ src/                      # DLL 私有实现
├─ third_party/
└─ tests/package_consumer/   # 安装包 find_package 冒烟工程
```

公共头不再依赖 `src/` 私有路径。新代码建议：

```cpp
#include <cef_sdk/cef_sdk.h>
```

原有代码仍可以使用：

```cpp
#include <cef_sdk.h>
```

兼容头会保留旧版本对 `jsapi` 命名空间的全局导入；规范头不会污染使用方命名空间。

## Preset 一览

```powershell
cmake --list-presets
cmake --build --list-presets
cmake --workflow --list-presets
```

| 类型 | Preset | 作用 |
|---|---|---|
| configure | `windows-x64` | VS 2022 x64，生成到 `out/build/windows-x64` |
| build | `debug` | 编译 Debug |
| build | `release` | 编译 Release |
| build | `install-debug` | 编译并安装 Debug 包内容 |
| build | `install-release` | 编译并安装 Release 包内容 |
| workflow | `package-all` | 配置、编译并安装 Debug + Release |

## 编译

首次配置：

```powershell
cmake --preset windows-x64
```

编译 Debug：

```powershell
cmake --build --preset debug --parallel
```

产物：

```text
out/build/windows-x64/bin/Debug/cef_sdk.dll
out/build/windows-x64/bin/Debug/cef_sdk.pdb
out/build/windows-x64/lib/Debug/cef_sdk.lib
```

编译 Release：

```powershell
cmake --build --preset release --parallel
```

产物：

```text
out/build/windows-x64/bin/Release/cef_sdk.dll
out/build/windows-x64/bin/Release/cef_sdk.pdb
out/build/windows-x64/lib/Release/cef_sdk.lib
```

Release 保留 `/O2` 优化，同时用 `/Zi` + `/DEBUG:FULL` 输出 PDB；不再为了调试符号强制 `/Od`。

## 打包

生成 Debug + Release 完整包：

```powershell
cmake --workflow --preset package-all
```

只安装某一种配置：

```powershell
cmake --build --preset install-debug --parallel
cmake --build --preset install-release --parallel
```

包目录固定为 `out/package/cef-sdk`，结构与 vcpkg 二进制包相近：

```text
out/package/cef-sdk/
├─ include/
│  ├─ cef_sdk.h
│  └─ cef_sdk/
│     ├─ cef_sdk.h
│     ├─ export.h
│     └─ jsapi.h
├─ lib/
│  └─ cef_sdk.lib            # Release 导入库
├─ bin/
│  ├─ cef_sdk.dll            # Release DLL/PDB
│  ├─ cef_sdk.pdb
│  ├─ libcef.dll ...         # Release CEF 运行时
│  ├─ *.pak / *.dat / *.bin
│  └─ locales/
├─ debug/
│  ├─ lib/cef_sdk.lib        # Debug 导入库
│  └─ bin/                   # Debug DLL/PDB、CEF 运行时和资源
└─ share/cef_sdk/
   ├─ cef_sdkConfig.cmake
   ├─ cef_sdkConfigVersion.cmake
   ├─ cef_sdkTargets*.cmake
   ├─ usage
   ├─ README.md
   └─ CEF-LICENSE.txt
```

`libcef.lib` 和 `cef_sandbox.lib` 是构建 SDK 的私有依赖，不进入 SDK 包；业务程序只链接
`cef_sdk.lib`。`libcef.dll` 等运行时依赖会进入 `bin`/`debug/bin`。

## 下游 CMake 使用

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

find_package(cef_sdk CONFIG REQUIRED)

add_executable(my_app WIN32 main.cpp)
target_link_libraries(my_app PRIVATE cef_sdk::cef_sdk)

# 构建后把匹配当前配置的 cef_sdk.dll、CEF DLL、PAK、DAT 和 locales
# 自动复制到 my_app.exe 同目录。
cef_sdk_deploy_runtime(my_app)
```

配置下游工程时传入包前缀：

```powershell
cmake -S . -B out/build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH=D:/path/to/cef-sdk/out/package/cef-sdk
```

导入目标会自动选择：

- Debug → `debug/lib/cef_sdk.lib`、`debug/bin/cef_sdk.dll`
- Release → `lib/cef_sdk.lib`、`bin/cef_sdk.dll`

## JSAPI 使用要点

业务模块继续通过 `CE_SDK_MODULE`、`CE_JS_REGISTER_FUNC` 和
`CE_JS_REGISTER_OBJ` 注册类式 JSAPI。默认会读取 EXE 同目录的
`jsapi.config.json`。

```cpp
#include <cef_sdk/cef_sdk.h>

class TextModule : public jsapi::ce_sdk_module<TextModule> {
public:
    CE_SDK_MODULE(TextModule);

private:
    static void normalizeTitle(void*, jsapi::ce_sdk_js_env*,
                      const jsapi::ce_sdk_args& args,
                      jsapi::ce_sdk_result& result,
                      jsapi::ce_sdk_exception&) {
        result.set(args.string(0));
    }

public:
    CE_JS_REGISTER_FUNC(normalizeTitle, 2, STR | _CALLBACK);
};
```

## 验证安装包

仓库提供了一个只依赖安装包的冒烟工程：

```powershell
cmake -S tests/package_consumer -B out/test/package_consumer `
  -G "Visual Studio 17 2022" -A x64 `
  "-DCMAKE_PREFIX_PATH=$PWD/out/package/cef-sdk"

cmake --build out/test/package_consumer --config Debug --parallel
cmake --build out/test/package_consumer --config Release --parallel
```

该测试会验证公共头、`find_package`、Debug/Release 导入库选择和运行时部署函数。

## CRT 与配置要求

- Debug 使用 `/MDd`，Release 使用 `/MD`。
- SDK、业务 EXE 和对应 CEF 二进制必须使用同一配置，禁止混用 Debug/Release。
- 所有目标必须为 x64。
- handler 在 browser 进程 UI 线程执行，耗时任务应异步处理。
