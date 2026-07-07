#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CPP_DIR="${ROOT_DIR}/industrial-agent-cpp"
BUILD_DIR="${CPP_DIR}/build"
OUT_DIR="${1:-${ROOT_DIR}/dist/third_party_cpp_integration}"
OUT_PARENT="$(dirname "${OUT_DIR}")"
OUT_NAME="$(basename "${OUT_DIR}")"

mkdir -p "${BUILD_DIR}"
cmake -S "${CPP_DIR}" -B "${BUILD_DIR}" -DBUILD_TESTS=ON
cmake --build "${BUILD_DIR}"

rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}/include/industrial_agent/c_api"
mkdir -p "${OUT_DIR}/lib"
mkdir -p "${OUT_DIR}/examples"
mkdir -p "${OUT_DIR}/docs"
mkdir -p "${OUT_DIR}/data_example"
mkdir -p "${OUT_DIR}/data"
mkdir -p "${OUT_DIR}/tests/fixtures/defect_golden"

cp "${CPP_DIR}/include/industrial_agent/c_api/defect_analysis.h" \
  "${OUT_DIR}/include/industrial_agent/c_api/"
cp "${BUILD_DIR}/lib/libindustrial_agent_core.a" \
  "${OUT_DIR}/lib/"
cp "${CPP_DIR}/examples/client_test_defect.cpp" \
  "${OUT_DIR}/examples/"
cp "${CPP_DIR}/examples/third_party_simulator.cpp" \
  "${OUT_DIR}/examples/"
cp "${ROOT_DIR}/docs/THIRD_PARTY_CPP_USAGE.md" \
  "${OUT_DIR}/docs/"
cp "${ROOT_DIR}/docs/THIRD_PARTY_CPP_OPERATION_GUIDE.md" \
  "${OUT_DIR}/docs/"
cp "${ROOT_DIR}/docs/CXX_INTEGRATION.md" \
  "${OUT_DIR}/docs/"
cp "${ROOT_DIR}/data_example/log_snippet.txt" \
  "${OUT_DIR}/data_example/"
cp "${ROOT_DIR}/tests/fixtures/defect_golden/t1_snippet_slim.json" \
  "${OUT_DIR}/tests/fixtures/defect_golden/"

cat > "${OUT_DIR}/README.md" <<'README'
# 第三方 C++ 缺陷检测 Agent 集成包

建议先阅读：

- `docs/THIRD_PARTY_CPP_USAGE.md`
- `docs/THIRD_PARTY_CPP_OPERATION_GUIDE.md`
- `docs/CXX_INTEGRATION.md`

核心文件：

- `include/industrial_agent/c_api/defect_analysis.h`
- `lib/libindustrial_agent_core.a`
- `examples/client_test_defect.cpp`
- `examples/third_party_simulator.cpp`

链接依赖：

- pthread
- sqlite3
- curl

当前推荐使用 `industrial_agent_analyze_defect()`，`industrial_agent_chat()` 仍属实验接口。

独立编译示例（在本目录下执行）：

```bash
g++ -std=c++20 examples/client_test_defect.cpp \
  -I include -L lib -lindustrial_agent_core -lsqlite3 -lcurl -lpthread \
  -o client_test_defect

g++ -std=c++20 examples/third_party_simulator.cpp \
  -I include -L lib -lindustrial_agent_core -lsqlite3 -lcurl -lpthread \
  -o third_party_simulator
```

如果本机 GCC 较旧、不识别 `-std=c++20`，可临时改用 `-std=c++2a`。
如果系统没有安装 sqlite3/libcurl 开发库，请在编译命令中增加对应 `-I` / `-L` / `-Wl,-rpath` 路径。

运行 t1 自测：

```bash
INDUSTRIAL_AGENT_REPO="$PWD" ./third_party_simulator --case t1 --invoke-llm 0
```

说明：交付包默认只内置 t1 的 `log_snippet.txt` 最小样例。t2 大日志场景需要完整项目中的 `data_example/app_20260613_180017.log`。
README

mkdir -p "${OUT_PARENT}"
tar -czf "${OUT_PARENT}/${OUT_NAME}.tar.gz" -C "${OUT_PARENT}" "${OUT_NAME}"

echo "Package directory: ${OUT_DIR}"
echo "Package archive:   ${OUT_PARENT}/${OUT_NAME}.tar.gz"
