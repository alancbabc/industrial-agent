cmake_minimum_required(VERSION 3.16)
project(industrial_agent CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTS "Build tests" OFF)
option(BUILD_API_SERVER "Build HTTP API server" ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# 第三方库目录
set(THIRD_PARTY_DIR ${CMAKE_SOURCE_DIR}/third_party)

# 检查 json.hpp 是否存在
if(NOT EXISTS ${THIRD_PARTY_DIR}/json.hpp)
    message(FATAL_ERROR "json.hpp not found in ${THIRD_PARTY_DIR}")
endif()

# 查找线程库
find_package(Threads REQUIRED)

# 项目包含目录
include_directories(
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/include/industrial_agent
  ${THIRD_PARTY_DIR}
)

# 所有头文件
set(ALL_HEADERS
  include/industrial_agent/schemas/types.h
  include/industrial_agent/schemas/task_plan.h
  include/industrial_agent/schemas/chat.h
  include/industrial_agent/schemas/result.h
  include/industrial_agent/schemas/data_request.h
  include/industrial_agent/schemas/backend_data.h
  include/industrial_agent/schemas/planner_decision.h
  include/industrial_agent/schemas/planning_output.h
  include/industrial_agent/schemas/session_context.h
  include/industrial_agent/schemas/api_error.h
)

# 所有源文件
set(ALL_SOURCES
  src/schemas/session_context.cpp
  src/schemas/task_plan.cpp
  src/schemas/data_request.cpp
  src/schemas/backend_data.cpp
  src/schemas/planning_output.cpp
  src/schemas/planner_decision.cpp
  src/schemas/result.cpp
  src/schemas/chat.cpp
  src/schemas/api_error.cpp
  src/core/config.cpp
  src/core/session_store.cpp
  src/core/debug_dump.cpp
  src/tools/math_safe.cpp
  src/tools/calculator.cpp
  src/operators/production.cpp
  src/services/mock_backend.cpp
  src/services/backend.cpp
  src/adapters/backend.cpp
  src/llm/qwen_client.cpp
  src/skills/math_expression.cpp
  src/graph/machine.cpp
  src/graph/nodes/planner.cpp
  src/graph/nodes/orchestrator.cpp
  src/graph/nodes/math_executor.cpp
  src/graph/nodes/data_fetch.cpp
  src/graph/nodes/compute_production.cpp
  src/graph/nodes/answer_production.cpp
  src/graph/nodes/general_chat.cpp
  src/agent/runner.cpp
)

# 核心库
add_library(industrial_agent_core STATIC ${ALL_SOURCES} ${ALL_HEADERS})
target_link_libraries(industrial_agent_core PUBLIC Threads::Threads)

# CLI 可执行文件
add_executable(industrial_agent_cli src/main.cpp src/cli.cpp)
target_link_libraries(industrial_agent_cli PRIVATE industrial_agent_core)

# API 服务器可执行文件
if(BUILD_API_SERVER)
  add_executable(industrial_agent_server src/server_main.cpp src/api/server.cpp src/api/routes.cpp)
  target_link_libraries(industrial_agent_server PRIVATE industrial_agent_core)
endif()

message(STATUS "CMake configuration complete")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
