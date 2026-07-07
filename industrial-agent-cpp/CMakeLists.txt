cmake_minimum_required(VERSION 3.16)
project(industrial_agent CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTS "Build defect golden tests" ON)
option(BUILD_API_SERVER "Build HTTP API server" ON)
option(BUILD_DEFECT_CLIENT "Build C API test client" ON)
option(BUILD_THIRD_PARTY_SIM "Build third-party line simulator" ON)
option(BUILD_SHARED_SDK "Build industrial_agent_core as a shared SDK library" OFF)
option(BUILD_WINDOWS_SDK "Convenience option for Windows SDK packaging" OFF)

if(BUILD_WINDOWS_SDK)
  set(BUILD_SHARED_SDK ON CACHE BOOL "Build industrial_agent_core as a shared SDK library" FORCE)
endif()

enable_testing()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

set(THIRD_PARTY_DIR ${CMAKE_SOURCE_DIR}/third_party)
if(NOT EXISTS ${THIRD_PARTY_DIR}/json.hpp)
  message(FATAL_ERROR "json.hpp not found in ${THIRD_PARTY_DIR}")
endif()

find_package(Threads REQUIRED)

if(WIN32)
  find_package(SQLite3 REQUIRED)
  find_package(CURL REQUIRED)

  set(SQLITE3_INCLUDE_DIR ${SQLite3_INCLUDE_DIRS})
  if(TARGET SQLite::SQLite3)
    set(SQLITE3_LIB SQLite::SQLite3)
  else()
    set(SQLITE3_LIB ${SQLite3_LIBRARIES})
  endif()

  set(CURL_INCLUDE_DIR ${CURL_INCLUDE_DIRS})
  if(TARGET CURL::libcurl)
    set(CURL_LIB CURL::libcurl)
  else()
    set(CURL_LIB ${CURL_LIBRARIES})
  endif()
else()
  # Prefer conda env headers/libs when system -dev packages are missing.
  if(DEFINED ENV{CONDA_PREFIX})
    set(_SEARCH_PREFIX "$ENV{CONDA_PREFIX}")
  elseif(EXISTS "$ENV{HOME}/miniconda3/envs/industrial-agent")
    set(_SEARCH_PREFIX "$ENV{HOME}/miniconda3/envs/industrial-agent")
  else()
    set(_SEARCH_PREFIX "")
  endif()

  find_path(SQLITE3_INCLUDE_DIR NAMES sqlite3.h
    PATHS ${_SEARCH_PREFIX}/include /usr/include)
  find_library(SQLITE3_LIB NAMES sqlite3
    PATHS ${_SEARCH_PREFIX}/lib /usr/lib/x86_64-linux-gnu)

  find_path(CURL_INCLUDE_DIR NAMES curl/curl.h
    PATHS ${_SEARCH_PREFIX}/include "$ENV{HOME}/miniconda3/include" /usr/include)
  find_library(CURL_LIB NAMES curl
    PATHS ${_SEARCH_PREFIX}/lib "$ENV{HOME}/miniconda3/lib" /usr/lib/x86_64-linux-gnu)

  if(NOT SQLITE3_INCLUDE_DIR OR NOT SQLITE3_LIB)
    message(FATAL_ERROR "sqlite3 not found; activate conda env industrial-agent or install libsqlite3-dev")
  endif()
  if(NOT CURL_INCLUDE_DIR OR NOT CURL_LIB)
    message(FATAL_ERROR "libcurl not found; install libcurl4-openssl-dev or use conda curl")
  endif()
endif()

include_directories(
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/include/industrial_agent
  ${THIRD_PARTY_DIR}
  ${SQLITE3_INCLUDE_DIR}
  ${CURL_INCLUDE_DIR}
)

set(CORE_SOURCES
  src/util/datetime_util.cpp
  src/net/http_client.cpp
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
  src/operators/detection_stats.cpp
  src/operators/defect.cpp
  src/services/log_event_parser.cpp
  src/services/detection_log_parser.cpp
  src/services/db_backend.cpp
  src/prompts/defect_analysis_context.cpp
  src/services/defect_analysis_run.cpp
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
  src/graph/nodes/defect_pipeline.cpp
  src/graph/nodes/general_chat.cpp
  src/agent/runner.cpp
  src/c_api/defect_analysis.cpp
)

set(INDUSTRIAL_AGENT_CORE_LIBRARY_TYPE STATIC)
if(BUILD_SHARED_SDK)
  set(INDUSTRIAL_AGENT_CORE_LIBRARY_TYPE SHARED)
endif()

add_library(industrial_agent_core ${INDUSTRIAL_AGENT_CORE_LIBRARY_TYPE} ${CORE_SOURCES})
if(BUILD_SHARED_SDK)
  target_compile_definitions(industrial_agent_core PRIVATE INDUSTRIAL_AGENT_BUILD_SHARED)
  set_target_properties(industrial_agent_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
if(MSVC)
  target_compile_definitions(industrial_agent_core PRIVATE
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32_LEAN_AND_MEAN)
endif()
target_link_libraries(industrial_agent_core PUBLIC Threads::Threads ${SQLITE3_LIB} ${CURL_LIB})
if(NOT WIN32 AND _SEARCH_PREFIX)
  target_link_directories(industrial_agent_core PUBLIC ${_SEARCH_PREFIX}/lib "$ENV{HOME}/miniconda3/lib")
endif()

add_executable(industrial_agent_cli src/main.cpp src/cli.cpp)
target_link_libraries(industrial_agent_cli PRIVATE industrial_agent_core)

if(BUILD_API_SERVER AND WIN32)
  add_executable(industrial_agent_server src/server_main.cpp src/api/server.cpp src/api/routes.cpp)
  target_link_libraries(industrial_agent_server PRIVATE industrial_agent_core)
endif()

if(BUILD_DEFECT_CLIENT)
  add_executable(client_test_defect examples/client_test_defect.cpp)
  target_link_libraries(client_test_defect PRIVATE industrial_agent_core)
endif()

if(BUILD_TESTS)
  add_executable(test_defect_golden tests/test_defect_golden.cpp)
  target_link_libraries(test_defect_golden PRIVATE industrial_agent_core)
  add_test(NAME defect_golden COMMAND test_defect_golden)
  set_tests_properties(defect_golden PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

if(BUILD_THIRD_PARTY_SIM)
  add_executable(third_party_simulator examples/third_party_simulator.cpp)
  target_link_libraries(third_party_simulator PRIVATE industrial_agent_core ${SQLITE3_LIB})
  add_test(NAME third_party_simulator_t1 COMMAND third_party_simulator --case t1 --invoke-llm 0)
  set_tests_properties(third_party_simulator_t1 PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  add_test(NAME third_party_simulator_t2 COMMAND third_party_simulator --case t2 --invoke-llm 0)
  set_tests_properties(third_party_simulator_t2 PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "SQLITE3: ${SQLITE3_LIB}")
message(STATUS "CURL: ${CURL_LIB}")
