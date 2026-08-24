cmake_minimum_required(VERSION 3.28)

project(flylab VERSION 0.1.0 LANGUAGES CXX)
include(CTest)

function(flylab_enable_test_assertions target)
  # Test sources use assert() for checks and a few test-only actions. Keep
  # those expressions enabled in Release without changing production flags.
  if(MSVC)
    target_compile_options(${target} PRIVATE /UNDEBUG)
  else()
    target_compile_options(${target} PRIVATE -UNDEBUG)
  endif()
endfunction()

if(WIN32)
  set(FLYLAB_DEFAULT_SERVER_COMPONENTS OFF)
  set(FLYLAB_DEFAULT_DESKTOP ON)
else()
  set(FLYLAB_DEFAULT_SERVER_COMPONENTS ON)
  set(FLYLAB_DEFAULT_DESKTOP OFF)
endif()

option(FLYLAB_BUILD_SERVER_COMPONENTS "Build the Linux core, server and worker"
       ${FLYLAB_DEFAULT_SERVER_COMPONENTS})
option(FLYLAB_BUILD_DESKTOP "Build the Qt desktop application" ${FLYLAB_DEFAULT_DESKTOP})
option(FLYLAB_BUILD_CUDA "Build the CUDA rate-network backend" OFF)
option(FLYLAB_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

if(FLYLAB_BUILD_DESKTOP AND NOT WIN32)
  message(FATAL_ERROR "The FlyLab desktop client is Windows-only; build Linux server components instead")
endif()
if(FLYLAB_BUILD_CUDA AND NOT FLYLAB_BUILD_SERVER_COMPONENTS)
  message(FATAL_ERROR "CUDA backend requires FLYLAB_BUILD_SERVER_COMPONENTS=ON")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(nlohmann_json 3.11 CONFIG REQUIRED)
if(WIN32)
  find_package(Protobuf CONFIG REQUIRED)
  find_package(gRPC CONFIG REQUIRED)
  set(FLYLAB_PROTOC $<TARGET_FILE:protobuf::protoc>)
  set(FLYLAB_GRPC_CPP_PLUGIN $<TARGET_FILE:gRPC::grpc_cpp_plugin>)
  set(FLYLAB_PROTOCOL_LIBRARIES gRPC::grpc++ protobuf::libprotobuf)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GRPC REQUIRED IMPORTED_TARGET grpc++)
  pkg_check_modules(PROTOBUF REQUIRED IMPORTED_TARGET protobuf)
  set(FLYLAB_PROTOC protoc)
  set(FLYLAB_GRPC_CPP_PLUGIN /usr/bin/grpc_cpp_plugin)
  set(FLYLAB_PROTOCOL_LIBRARIES PkgConfig::GRPC PkgConfig::PROTOBUF)
endif()

set(FLYLAB_PROTO_FILE ${CMAKE_CURRENT_SOURCE_DIR}/protocol/flylab.proto)
set(FLYLAB_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(FLYLAB_PROTO_SRC ${FLYLAB_GENERATED_DIR}/flylab.pb.cc)
set(FLYLAB_PROTO_HDR ${FLYLAB_GENERATED_DIR}/flylab.pb.h)
set(FLYLAB_GRPC_SRC ${FLYLAB_GENERATED_DIR}/flylab.grpc.pb.cc)
set(FLYLAB_GRPC_HDR ${FLYLAB_GENERATED_DIR}/flylab.grpc.pb.h)

add_custom_command(
  OUTPUT ${FLYLAB_PROTO_SRC} ${FLYLAB_PROTO_HDR} ${FLYLAB_GRPC_SRC} ${FLYLAB_GRPC_HDR}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${FLYLAB_GENERATED_DIR}
  COMMAND ${FLYLAB_PROTOC}
    --cpp_out=${FLYLAB_GENERATED_DIR}
    --grpc_out=${FLYLAB_GENERATED_DIR}
    --plugin=protoc-gen-grpc=${FLYLAB_GRPC_CPP_PLUGIN}
    -I ${CMAKE_CURRENT_SOURCE_DIR}/protocol
    ${FLYLAB_PROTO_FILE}
  DEPENDS ${FLYLAB_PROTO_FILE}
  VERBATIM
)
add_library(flylab_protocol ${FLYLAB_PROTO_SRC} ${FLYLAB_GRPC_SRC})
target_include_directories(flylab_protocol PUBLIC ${FLYLAB_GENERATED_DIR})
target_link_libraries(flylab_protocol PUBLIC ${FLYLAB_PROTOCOL_LIBRARIES})

add_executable(flylab-submit apps/submit/main.cpp)
target_link_libraries(flylab-submit PRIVATE flylab_protocol)

if(FLYLAB_BUILD_SERVER_COMPONENTS)
  if(FLYLAB_BUILD_CUDA)
    enable_language(CUDA)
    find_package(CUDAToolkit 12.9 REQUIRED)
    add_library(flylab_cuda cuda/rate_network_cuda.cu)
    target_include_directories(flylab_cuda PUBLIC cuda core/include)
    target_link_libraries(flylab_cuda PUBLIC CUDA::cudart)
    target_compile_features(flylab_cuda PUBLIC cuda_std_20)
  endif()

  add_library(flylab_core
      core/src/bundle_analysis.cpp
      core/src/banc_bundle.cpp
      core/src/experiment.cpp
      core/src/codex_importer.cpp
      core/src/csv.cpp
      core/src/graph.cpp
      core/src/python_runner.cpp
      core/src/rate_network.cpp
      core/src/run_event.cpp
      core/src/run_manifest.cpp
      core/src/simulation_engine.cpp
      core/src/subgraph_bundle.cpp
      core/src/synthetic_bundle.cpp
      core/src/run_store.cpp
      core/src/run_logger.cpp
  )
  target_include_directories(flylab_core PUBLIC core/include)
  target_link_libraries(flylab_core PUBLIC nlohmann_json::nlohmann_json)
  target_compile_features(flylab_core PUBLIC cxx_std_20)
  if(FLYLAB_BUILD_CUDA)
    target_link_libraries(flylab_core PUBLIC flylab_cuda)
    target_compile_definitions(flylab_core PRIVATE FLYLAB_HAS_CUDA=1)
  endif()

  if(MSVC)
    target_compile_options(flylab_core PRIVATE /W4 /permissive-)
  else()
    target_compile_options(flylab_core PRIVATE -Wall -Wextra -Wpedantic)
    if(FLYLAB_WARNINGS_AS_ERRORS)
      target_compile_options(flylab_core PRIVATE -Werror)
    endif()
  endif()

  add_library(flylab_server_support apps/server/gpu_monitor.cpp)
  target_include_directories(flylab_server_support PUBLIC apps/server)
  target_compile_features(flylab_server_support PUBLIC cxx_std_20)
  if(NOT MSVC)
    target_compile_options(flylab_server_support PRIVATE -Wall -Wextra -Wpedantic)
    if(FLYLAB_WARNINGS_AS_ERRORS)
      target_compile_options(flylab_server_support PRIVATE -Werror)
    endif()
  endif()
  add_executable(flylab-server apps/server/main.cpp)
  target_link_libraries(flylab-server PRIVATE flylab_core flylab_protocol flylab_server_support)
  target_compile_definitions(flylab-server PRIVATE
    FLYLAB_PYTHON_HOST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/python_runner/host.py")
  if(FLYLAB_BUILD_CUDA)
    target_compile_definitions(flylab-server PRIVATE FLYLAB_HAS_CUDA=1)
  endif()
  add_executable(flylab-worker apps/worker/main.cpp)
  target_link_libraries(flylab-worker PRIVATE flylab_core)
  add_executable(flylab-recover apps/recover/main.cpp)
  target_link_libraries(flylab-recover PRIVATE flylab_core)
  add_executable(flylab-import-codex apps/import_codex/main.cpp)
  target_link_libraries(flylab-import-codex PRIVATE flylab_core)
  if(NOT WIN32)
    add_executable(flylab-import-banc apps/import_banc/main.cpp)
    target_link_libraries(flylab-import-banc PRIVATE flylab_core)
    target_compile_definitions(flylab-import-banc PRIVATE
      FLYLAB_BANC_EXPORT_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/banc_tools/export_bundle.py"
      FLYLAB_BANC_DEFAULT_PYTHON="${CMAKE_CURRENT_SOURCE_DIR}/out/tools/banc-venv/bin/python")
  endif()
  add_executable(flylab-inspect-bundle apps/inspect_bundle/main.cpp)
  target_link_libraries(flylab-inspect-bundle PRIVATE flylab_core)
  add_executable(flylab-benchmark apps/benchmark/main.cpp)
  target_link_libraries(flylab-benchmark PRIVATE flylab_core)
  add_executable(flylab-generate-synthetic-bundle apps/generate_synthetic_bundle/main.cpp)
  target_link_libraries(flylab-generate-synthetic-bundle PRIVATE flylab_core)
  if(NOT WIN32)
    add_executable(flylab-python-runner apps/python_runner/main.cpp)
    target_link_libraries(flylab-python-runner PRIVATE flylab_core)
    target_compile_definitions(flylab-python-runner PRIVATE
      FLYLAB_PYTHON_HOST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/python_runner/host.py")
  endif()

  if(BUILD_TESTING)
    add_executable(flylab-run-state-test tests/run_state_test.cpp)
    target_link_libraries(flylab-run-state-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-run-state-test)
    add_test(NAME flylab-run-state COMMAND flylab-run-state-test)
    add_executable(flylab-rate-network-test tests/rate_network_test.cpp)
    target_link_libraries(flylab-rate-network-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-rate-network-test)
    add_test(NAME flylab-rate-network COMMAND flylab-rate-network-test)
    add_executable(flylab-simulation-engine-test tests/simulation_engine_test.cpp)
    target_link_libraries(flylab-simulation-engine-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-simulation-engine-test)
    add_test(NAME flylab-simulation-engine COMMAND flylab-simulation-engine-test)
    set_tests_properties(flylab-simulation-engine PROPERTIES
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(flylab-codex-importer-test tests/codex_importer_test.cpp)
    target_link_libraries(flylab-codex-importer-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-codex-importer-test)
    add_test(NAME flylab-codex-importer COMMAND flylab-codex-importer-test)
    set_tests_properties(flylab-codex-importer PROPERTIES
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(flylab-csv-test tests/csv_test.cpp)
    target_link_libraries(flylab-csv-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-csv-test)
    add_test(NAME flylab-csv COMMAND flylab-csv-test)
    add_executable(flylab-bundle-analysis-test tests/bundle_analysis_test.cpp)
    target_link_libraries(flylab-bundle-analysis-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-bundle-analysis-test)
    add_test(NAME flylab-bundle-analysis COMMAND flylab-bundle-analysis-test)
    set_tests_properties(flylab-bundle-analysis PROPERTIES
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(flylab-banc-bundle-test tests/banc_bundle_test.cpp)
    target_link_libraries(flylab-banc-bundle-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-banc-bundle-test)
    add_test(NAME flylab-banc-bundle COMMAND flylab-banc-bundle-test)
    add_test(NAME flylab-benchmark-cpu COMMAND flylab-benchmark
      experiments/self_vs_external.json --backend cpu --repeats 2 --warmup 1)
    set_tests_properties(flylab-benchmark-cpu PROPERTIES
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(flylab-synthetic-bundle-test tests/synthetic_bundle_test.cpp)
    target_link_libraries(flylab-synthetic-bundle-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-synthetic-bundle-test)
    add_test(NAME flylab-synthetic-bundle COMMAND flylab-synthetic-bundle-test)
    add_executable(flylab-run-event-test tests/run_event_test.cpp)
    target_link_libraries(flylab-run-event-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-run-event-test)
    add_test(NAME flylab-run-event COMMAND flylab-run-event-test)
    add_executable(flylab-run-store-test tests/run_store_test.cpp)
    target_link_libraries(flylab-run-store-test PRIVATE flylab_core)
    flylab_enable_test_assertions(flylab-run-store-test)
    add_test(NAME flylab-run-store COMMAND flylab-run-store-test)
    add_executable(flylab-gpu-monitor-test tests/gpu_monitor_test.cpp)
    target_link_libraries(flylab-gpu-monitor-test PRIVATE flylab_server_support)
    flylab_enable_test_assertions(flylab-gpu-monitor-test)
    add_test(NAME flylab-gpu-monitor COMMAND flylab-gpu-monitor-test)
    if(NOT WIN32)
      add_executable(flylab-python-runner-test tests/python_runner_test.cpp)
      target_link_libraries(flylab-python-runner-test PRIVATE flylab_core)
      flylab_enable_test_assertions(flylab-python-runner-test)
      target_compile_definitions(flylab-python-runner-test PRIVATE
        FLYLAB_PYTHON_HOST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/python_runner/host.py")
      add_test(NAME flylab-python-runner COMMAND flylab-python-runner-test)
      set_tests_properties(flylab-python-runner PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    if(FLYLAB_BUILD_CUDA)
      add_executable(flylab-cuda-parity-test tests/cuda_parity_test.cpp)
      target_link_libraries(flylab-cuda-parity-test PRIVATE flylab_core)
      flylab_enable_test_assertions(flylab-cuda-parity-test)
      add_test(NAME flylab-cuda-parity COMMAND flylab-cuda-parity-test)
      set_tests_properties(flylab-cuda-parity PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
  endif()

endif()

if(FLYLAB_BUILD_DESKTOP)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
  qt_standard_project_setup()
  add_library(flylab_desktop_lib
      apps/desktop/connection_dialog.cpp
      apps/desktop/crash_diagnostics.cpp
      apps/desktop/desktop_api_client.cpp
      apps/desktop/desktop_logger.cpp
      apps/desktop/i18n/source_translator.cpp
      apps/desktop/main_window.cpp
      apps/desktop/main_window_experiment.cpp
      apps/desktop/main_window_monitor.cpp
      apps/desktop/main_window_python.cpp
      apps/desktop/model_profile.cpp
      apps/desktop/network_viewport.cpp
      apps/desktop/python_syntax_highlighter.cpp
      apps/desktop/python_execution_worker.cpp
      apps/desktop/server_monitor.cpp
  )
  target_include_directories(flylab_desktop_lib PUBLIC apps/desktop)
  target_compile_definitions(flylab_desktop_lib PRIVATE
      FLYLAB_SOURCE_LANGUAGE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/languages"
      FLYLAB_SOURCE_MODEL_CATALOG="${CMAKE_CURRENT_SOURCE_DIR}/profiles/model_catalog.json")
  target_link_libraries(flylab_desktop_lib PUBLIC
      flylab_protocol nlohmann_json::nlohmann_json Qt6::Widgets)
  if(WIN32)
    target_link_libraries(flylab_desktop_lib PUBLIC dbghelp)
  endif()
  target_compile_features(flylab_desktop_lib PUBLIC cxx_std_20)
  if(MSVC)
    target_compile_options(flylab_desktop_lib PRIVATE /W4 /permissive-)
  else()
    target_compile_options(flylab_desktop_lib PRIVATE -Wall -Wextra -Wpedantic)
    if(FLYLAB_WARNINGS_AS_ERRORS)
      target_compile_options(flylab_desktop_lib PRIVATE -Werror)
    endif()
  endif()
  if(WIN32)
    add_executable(flylab-desktop WIN32 apps/desktop/main.cpp)
  else()
    add_executable(flylab-desktop apps/desktop/main.cpp)
  endif()
  target_link_libraries(flylab-desktop PRIVATE flylab_desktop_lib)

  if(WIN32)
    add_custom_command(TARGET flylab-desktop POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory
              "$<TARGET_FILE_DIR:flylab-desktop>/platforms"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>"
              "$<TARGET_FILE_DIR:flylab-desktop>/platforms/"
      VERBATIM)
    add_custom_target(flylab-language-catalogs ALL
      COMMAND ${CMAKE_COMMAND} -E copy_directory
              "${CMAKE_CURRENT_SOURCE_DIR}/languages"
              "$<TARGET_FILE_DIR:flylab-desktop>/languages"
      DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/languages/flylab_ru.ts"
        "${CMAKE_CURRENT_SOURCE_DIR}/languages/flylab_en.ts"
      VERBATIM)
    add_dependencies(flylab-desktop flylab-language-catalogs)
    add_custom_target(flylab-model-profiles ALL
      COMMAND ${CMAKE_COMMAND} -E copy_directory
              "${CMAKE_CURRENT_SOURCE_DIR}/profiles"
              "$<TARGET_FILE_DIR:flylab-desktop>/profiles"
      DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/profiles/model_catalog.json"
      VERBATIM)
    add_dependencies(flylab-desktop flylab-model-profiles)
  endif()

  if(BUILD_TESTING)
    add_executable(flylab-desktop-logger-test tests/desktop_logger_test.cpp)
    target_link_libraries(flylab-desktop-logger-test PRIVATE flylab_desktop_lib)
    flylab_enable_test_assertions(flylab-desktop-logger-test)
    add_test(NAME flylab-desktop-logger COMMAND flylab-desktop-logger-test)
    add_executable(flylab-desktop-shell-test tests/desktop_shell_test.cpp)
    target_link_libraries(flylab-desktop-shell-test PRIVATE flylab_desktop_lib)
    flylab_enable_test_assertions(flylab-desktop-shell-test)
    add_test(NAME flylab-desktop-shell COMMAND flylab-desktop-shell-test)
    add_executable(flylab-model-profile-test tests/model_profile_test.cpp)
    target_link_libraries(flylab-model-profile-test PRIVATE flylab_desktop_lib)
    target_compile_definitions(flylab-model-profile-test PRIVATE
        FLYLAB_TEST_MODEL_CATALOG="${CMAKE_CURRENT_SOURCE_DIR}/profiles/model_catalog.json")
    flylab_enable_test_assertions(flylab-model-profile-test)
    add_test(NAME flylab-model-profile COMMAND flylab-model-profile-test)
    if(WIN32)
      add_custom_command(TARGET flylab-desktop-shell-test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:flylab-desktop-shell-test>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>"
                "$<TARGET_FILE_DIR:flylab-desktop-shell-test>/platforms/"
        VERBATIM)
    else()
      set_tests_properties(flylab-desktop-shell PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
  endif()
endif()
