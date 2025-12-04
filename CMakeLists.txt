cmake_minimum_required(VERSION 3.14)
project(workflow_gateway LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Release)

# ============ 查找 Workflow ============
find_package(workflow REQUIRED)
if(NOT workflow_FOUND)
    message(FATAL_ERROR "libworkflow-dev 未安装！执行：sudo apt install libworkflow-dev")
endif()

# ============ 查找 OpenSSL ============
find_package(OpenSSL REQUIRED)

# ============ 查找 hiredis（Ubuntu 经典坑） ============
find_path(HIREDIS_HEADER hiredis/hiredis.h)
find_library(HIREDIS_LIB hiredis)
if(NOT HIREDIS_HEADER OR NOT HIREDIS_LIB)
    message(FATAL_ERROR "hiredis 未找到！执行：sudo apt install libhiredis-dev")
endif()

# ============ 查找 spdlog 和 nlohmann_json ============
find_package(spdlog REQUIRED)
find_package(nlohmann_json REQUIRED)

# ============ 创建可执行文件 ============
add_executable(gateway
    src/main.cc
    src/GatewayServer.cc
    src/MyRouteManager.cc
    src/RateLimiter.cc
    src/MyUpstreamManager.cc
)

# ============ 链接库 ============
target_include_directories(gateway PRIVATE
    ${WORKFLOW_INCLUDE_DIRS}
    ${HIREDIS_HEADER}
    ${OPENSSL_INCLUDE_DIR}
)

target_link_libraries(gateway PRIVATE
    workflow
    ${HIREDIS_LIB}
    OpenSSL::SSL
    OpenSSL::Crypto
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    pthread
    dl
)

# ============ 复制配置文件 ============ 
file(COPY ${CMAKE_SOURCE_DIR}/config DESTINATION ${CMAKE_BINARY_DIR})