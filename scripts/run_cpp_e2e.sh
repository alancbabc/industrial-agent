#!/usr/bin/env bash
# C++ 模拟产线全链路：build → golden test → simulator → compare
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
export INDUSTRIAL_AGENT_REPO="$REPO_ROOT"
export CONDA_PREFIX="${CONDA_PREFIX:-$HOME/miniconda3/envs/industrial-agent}"

CPP_BUILD="$REPO_ROOT/industrial-agent-cpp/build"
export LD_LIBRARY_PATH="${CONDA_PREFIX}/lib:${LD_LIBRARY_PATH:-}"

echo "=== [1/5] CMake build ==="
mkdir -p "$CPP_BUILD"
cd "$CPP_BUILD"
cmake .. -DBUILD_TESTS=ON -DBUILD_DEFECT_CLIENT=ON -DBUILD_THIRD_PARTY_SIM=ON
cmake --build . -j"$(nproc)"

echo "=== [2/5] test_defect_golden (uses detection.db + log_snippet) ==="
# Ensure detection.db has log_snippet for unit test
if [[ ! -f "$REPO_ROOT/data/detection.db" ]]; then
  echo "Importing log_snippet into detection.db..."
  conda run -n industrial-agent python "$REPO_ROOT/scripts/import_detection_log.py" \
    --log "$REPO_ROOT/data_example/log_snippet.txt" --replace
fi
./bin/test_defect_golden

echo "=== [3/5] third_party_simulator T1 (stats) ==="
./bin/third_party_simulator --case t1 --invoke-llm 0

echo "=== [4/5] Python baseline + compare ==="
conda run -n industrial-agent python "$REPO_ROOT/scripts/compare_cpp_python_defect.py" --case t1

if [[ "${INVOKE_LLM:-0}" == "1" ]]; then
  echo "=== [5/5] third_party_simulator T1 with LLM ==="
  set -a
  # shellcheck disable=SC1091
  source "$REPO_ROOT/.env" 2>/dev/null || true
  set +a
  ./bin/third_party_simulator --case t1 --invoke-llm 1
else
  echo "=== [5/5] Skipped LLM (set INVOKE_LLM=1 to enable) ==="
fi

echo "=== ALL PASSED ==="
