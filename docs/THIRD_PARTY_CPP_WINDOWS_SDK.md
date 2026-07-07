# 第三方 C++ Windows SDK 切换计划

本文档用于把现有 Linux 静态库交付包切换为 Windows SDK 交付包。

当前判断：

- 现有 `third_party_cpp_integration.tar.gz` 是 Linux 验证包，核心产物为 `libindustrial_agent_core.a`。
- Windows 产线软件不能直接消费 Linux `.a` 静态库，也不能直接套用 `g++/pthread` 链接说明。
- C ABI、SQLite `detection_log` 表契约、测试数据、缺陷统计语义可以复用。
- 需要重新产品化 Windows 二进制、构建脚本、依赖说明、示例工程和验收流程。

---

## 阶段 0：输入确认

目标：锁定 Windows SDK 的真实消费方式，避免做出不能被宿主软件使用的包。

需要确认：

| 项 | 推荐口径 | 说明 |
|---|---|---|
| 目标 OS | Windows x64 | 先不覆盖 32 位 |
| 编译器 | MSVC / Visual Studio | 贴近多数 Windows 工业软件平台 |
| SDK 形态 | DLL + import lib + C ABI header | 宿主可链接 `.lib` 或运行时加载 `.dll` |
| C++ 标准 | C++20 | 与当前实现保持一致 |
| 首版 LLM | 默认关闭 `invoke_llm=0` | 先跑通确定性统计，降低 curl/网络依赖风险 |
| 数据库 | SQLite 文件 | 继续复用 `sqlite:///path/to/detection.db` |

阶段输出：

- Windows SDK 技术口径确认。
- Visual Studio 版本、目标架构、运行库策略确认。
- sqlite3/libcurl 来源确认，例如 vcpkg、预编译二进制或随包分发。

---

## 阶段 1：源码级 Windows SDK 适配

目标：在不破坏 Linux 交付包的前提下，让同一套源码可以构建 Windows DLL。

已执行/应执行事项：

| 项 | 状态 | 说明 |
|---|---|---|
| C ABI 导出宏 | 已加入 | `INDUSTRIAL_AGENT_API` 支持 `__declspec(dllexport/dllimport)` |
| 调用约定宏 | 已加入 | `INDUSTRIAL_AGENT_CALL` 在 Windows 下默认为 `__cdecl` |
| CMake shared SDK 开关 | 已加入 | `BUILD_SHARED_SDK=ON` 构建 shared library |
| Windows SDK 便捷开关 | 已加入 | `BUILD_WINDOWS_SDK=ON` 自动打开 shared SDK |
| Linux 静态库兼容 | 保留 | 默认仍为 static library |
| MSVC 编译定义 | 已加入 | `_CRT_SECURE_NO_WARNINGS`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN` |

阶段验收：

```powershell
cmake -S industrial-agent-cpp -B industrial-agent-cpp/build-windows `
  -DBUILD_WINDOWS_SDK=ON `
  -DBUILD_TESTS=ON `
  -DBUILD_API_SERVER=OFF

cmake --build industrial-agent-cpp/build-windows --config Release
```

预期产物：

```text
industrial-agent-cpp/build-windows/bin/Release/industrial_agent_core.dll
industrial-agent-cpp/build-windows/lib/Release/industrial_agent_core.lib
industrial-agent-cpp/build-windows/bin/Release/client_test_defect.exe
industrial-agent-cpp/build-windows/bin/Release/third_party_simulator.exe
```

---

## 阶段 2：Windows 依赖收敛

目标：让 SDK 使用者拿到包后知道依赖从哪里来、放在哪里、如何排查。

需要处理：

| 依赖 | 用途 | Windows 建议 |
|---|---|---|
| SQLite3 | 读取 `detection_log` | 优先用 vcpkg 或随 SDK 提供 `sqlite3.dll/.lib` |
| libcurl | LLM HTTP 调用 | 首版可保留依赖但默认 `invoke_llm=0`；后续决定是否随包 |
| MSVC Runtime | 运行 DLL/EXE | 明确 `/MD` 运行库和 VC Redistributable 要求 |
| CMake package path | 查找依赖 | 文档化 `CMAKE_PREFIX_PATH` 或 vcpkg toolchain |

推荐 vcpkg 示例：

```powershell
vcpkg install sqlite3:x64-windows curl:x64-windows

cmake -S industrial-agent-cpp -B industrial-agent-cpp/build-windows `
  -DBUILD_WINDOWS_SDK=ON `
  -DBUILD_TESTS=ON `
  -DBUILD_API_SERVER=OFF `
  -DCMAKE_TOOLCHAIN_FILE=C:/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake
```

阶段验收：

- `find_package(SQLite3 REQUIRED)` 能找到 SQLite。
- `find_package(CURL REQUIRED)` 能找到 libcurl。
- 示例程序启动时不缺 DLL。

---

## 阶段 3：Windows SDK 打包

目标：形成可交付的 Windows SDK 压缩包。

推荐包结构：

```text
third_party_cpp_windows_sdk/
  include/
    industrial_agent/c_api/defect_analysis.h
  bin/
    industrial_agent_core.dll
    client_test_defect.exe
    third_party_simulator.exe
  lib/
    industrial_agent_core.lib
  examples/
    client_test_defect.cpp
    third_party_simulator.cpp
  data/
  data_example/
    log_snippet.txt
  tests/
    fixtures/defect_golden/t1_snippet_slim.json
  docs/
    THIRD_PARTY_CPP_USAGE.md
    THIRD_PARTY_CPP_OPERATION_GUIDE.md
    CXX_INTEGRATION.md
    THIRD_PARTY_CPP_WINDOWS_SDK.md
  README_WINDOWS.md
```

Windows 打包脚本：

```powershell
powershell -ExecutionPolicy Bypass -File scripts/package_third_party_cpp_windows.ps1
```

阶段验收：

- 生成 `dist/third_party_cpp_windows_sdk.zip`。
- 解压后包含 `.dll/.lib/.h/examples/docs/data_example/tests`。
- 示例程序可在 SDK 解压目录内运行。

---

## 阶段 4：功能验收

目标：证明 Windows SDK 的业务输出与 Linux/Python 基线一致。

最低验收：

| 测试 | 预期 |
|---|---|
| `client_test_defect.exe` | 可调用 C ABI 并返回 JSON |
| `third_party_simulator.exe --case t1 --invoke-llm 0` | 24 cap / 1 NG |
| `ctest -C Release --output-on-failure` | 已注册测试通过 |
| 返回内存释放 | 必须使用 `industrial_agent_free_string()` |

扩展验收：

| 测试 | 预期 |
|---|---|
| t2 大日志 | 336 cap / 10 NG |
| 宿主软件链接 `.lib` | 编译通过并能运行 |
| 宿主软件 `LoadLibrary` | 能加载 DLL 并获取函数地址 |
| `invoke_llm=1` | curl/DashScope 配置正确时返回 `llm_answer` |

---

## 阶段 5：交付边界与后续强化

首版 Windows SDK 应明确边界：

- 推荐主接口是 `industrial_agent_analyze_defect()`。
- `industrial_agent_chat()` 仍属于实验接口，不作为首版强依赖。
- 首版建议宿主串行调用，暂不承诺多线程并发安全。
- LLM 不参与数值计算，数值以 `llm_stats_view` / `metrics_summary` 为准。
- SQLite 读写时序由宿主控制，建议写入完成后再分析。

后续强化：

- 多线程压力测试。
- DLL 版本号和 ABI 兼容策略。
- Windows CI 构建。
- 完整离线依赖包。
- 更丰富的宿主集成示例，例如 C# P/Invoke、动态加载 C++ 示例。
