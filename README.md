# Workflow API Gateway (High-Performance C++ Gateway)

## 📖 项目介绍 (Introduction)

本项目是一个基于 **Sogou C++ Workflow** 异步调度框架开发的高性能、轻量级 API 网关。它充分利用了 Workflow 的串行与并行任务流机制，实现了全异步非阻塞的 HTTP 请求转发。

该网关旨在解决高并发场景下的流量接入问题，集成了动态路由、负载均衡、分布式限流等核心功能，能够以极低的资源占用处理十万级 QPS 的吞吐量（**wrk测试**）。

### 技术栈

  * **核心框架**: [Sogou Workflow](https://github.com/sogou/workflow) (C++17)
  * **中间件**: Redis (用于分布式限流)
  * **依赖库**: OpenSSL, Hiredis, nlohmann/json, spdlog
  * **构建工具**: CMake

-----

## ✨ 核心功能 (Features)

  * **反向代理 (Reverse Proxy)**: 高效的 HTTP 流量转发，支持 Keep-Alive。
  * **负载均衡 (Load Balancing)**: 支持加权轮询 (Weighted Random) 和一致性哈希 (Consistent Hash) 等多种策略。
  * **动态路由 (Dynamic Routing)**: 支持基于路径前缀的路由匹配，且支持**热更新 (Hot Reload)**，无需重启即可加载新的路由规则。
  * **分布式限流 (Distributed Rate Limiting)**: 基于 Redis + Lua 脚本实现的**令牌桶算法**，精准控制服务流量，防止雪崩。
  * **全异步架构**: 也就是 Request -\> Redis -\> Upstream -\> Response 的全链路异步化，消除线程阻塞。

-----

## 🔄 主要流程 (Main Workflow)

网关处理一个请求的生命周期完全基于 Workflow 的 `Series` (串行任务流) 机制，具体步骤如下：

1.  **请求接入**:
    `WFHttpServer` 接收客户端请求，将上下文封装为 `WFHttpTask`，进入 `gateway_process` 回调。

2.  **路由匹配**:
    调用 `MyRouteManager`，根据请求 URI 查找对应的 Upstream Name（上游服务名）。如果未匹配，直接返回 404。

3.  **异步限流 (Pre-Check)**:

      * 网关不会同步等待 Redis 结果，而是创建一个 `WFRedisTask` 任务。
      * 该任务执行 Lua 脚本检查令牌桶状态。
      * **关键点**: Redis 任务被加入到当前的 `Series` 中。线程释放去处理其他请求，等待 Redis 异步回调。

4.  **代理转发 (Proxying)**:

      * 在 Redis 任务的回调函数中，如果限流通过，则创建指向后端的 `WFHttpTask` (Proxy Task)。
      * **请求重组**: 复制客户端的 Method、Headers 和 Body 到 Proxy Task。
      * **负载均衡**: Workflow 内部根据 Upstream Name 自动选择一个健康的后端节点（如 `127.0.0.1:8081`）。
      * Proxy Task 被 `push_back` 到当前 Series，继续执行。

5.  **响应清洗与回包**:

      * 后端服务返回响应后，触发 Proxy Task 的回调。
      * **头部清洗**: 网关复制后端响应码和 Body，但**剔除** `Content-Length`、`Transfer-Encoding`、`Content-Encoding` 等逐跳头部。（通过手动遍历上游响应头，并结合**黑名单过滤机制**来实现）
      * **最终响应**: 框架自动计算正确的头部，将最终结果写回客户端。

-----

## ⚠️ 项目难点与技术挑战 (Difficulties)

### 1\. 从同步思维到全异步思维的转变

  * **问题**: 传统的同步编程习惯容易导致在限流逻辑中使用 `wait()` 等待 Redis 返回。在 Workflow 这种少量线程（默认等于 CPU 核数）的架构中，任何阻塞都会导致 QPS 被锁死（例如 4 核只能跑 4000 QPS）。
  * **解决**: 利用 `SeriesWork` 机制，将“Redis 限流任务”和“HTTP 转发任务”串联。通过回调嵌套 (Callback Hell 的优化版) 决定下一步操作，确保线程永远处于“发射即不管”的高效状态。

### 2\. HTTP 协议的“透明代理”陷阱 (Header Handling)

  * **问题**: 直接使用 `std::move` 搬运后端响应头是致命错误。
      * 如果后端返回 `Transfer-Encoding: chunked`，框架层会自动解码 Body。如果网关仍透传 Chunked 头部给客户端，客户端会因为 Body 格式不匹配（非分块）而报错。
      * 如果后端返回 gzip 压缩数据，框架自动解压。如果网关透传原 `Content-Length`，客户端会因为接收到的字节数（解压后）与头部长度不符，导致连接中断 (`transfer closed`)。
  * **解决**: 建立**头部黑名单机制**。在转发响应时，强制过滤掉描述传输层属性的头部（如 `Connection`, `Content-Length`），让 Workflow 根据当前内存中的真实 Body 重新生成正确的协议头。

### 3\. 高并发下的路由表读写竞争

  * **问题**: 路由匹配是最高频的操作（每次请求一次）。如果使用普通的 `std::mutex`，在万级 QPS 下所有请求都会在查表时排队，造成严重的锁竞争瓶颈。
  * **解决**: 采用“读写锁”策略 (如 `std::shared_mutex` 或 RCU 思想)。路由匹配作为“读操作”并发执行，互不干扰；仅在 `reload` 热更新配置时加“写锁”，最大化并发性能。

### 4\. 异步回调中的对象生命周期管理

  * **问题**: 在 C++ Lambda 回调中，如果按引用捕获 (`[&]`) 局部变量（如请求 URL），当异步回调触发时，原栈帧已销毁，导致悬垂引用（Dangling Reference）和程序崩溃 (Segfault)。
  * **解决**: 严格控制 Lambda 捕获列表，对于字符串等轻量对象采用**值捕获** (`[url]`)，对于需要跨任务共享的对象利用 Workflow 的 `user_data` 或任务间的上下文传递机制。

-----

## 🚀 快速开始 (Getting Started)

### 1\. 环境依赖

  * Linux (Ubuntu/CentOS)
  * C++17 Compiler (GCC/Clang)
  * [Workflow](https://github.com/sogou/workflow)
  * OpenSSL, Hiredis

### 2\. 编译项目

```bash
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j(nproc）
```

### 3\. 配置文件

确保 `config/` 目录下有以下文件：

  * `routes.json`: 配置路径到服务的映射。
  * `gateway.json`: 配置 Redis 地址和全局限流阈值。

### 4\. 运行

```bash
./gateway
```