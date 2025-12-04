#include "MyUpstreamManager.h"
#include <workflow/UpstreamManager.h>
#include <workflow/UpstreamPolicies.h> 

void init_upstreams() {
    // --- 1. 配置 user-service (普通权重轮询) ---
    UpstreamManager::upstream_create_weighted_random(
        "user-service", 
        false // try_another: 连接失败是否尝试下一个节点 (false=不尝试，直接报错)
    );

    // 添加节点 (AddressParams 是可选的，默认权重为1)
    struct AddressParams params = ADDRESS_PARAMS_DEFAULT;
    
    // 假设你有这两个后端地址
    UpstreamManager::upstream_add_server("user-service", "127.0.0.1:8081");
    UpstreamManager::upstream_add_server("user-service", "127.0.0.1:8082");


    // --- 2. 配置 order-service (一致性哈希) ---
    UpstreamManager::upstream_create_consistent_hash(
        "order-service",
        nullptr // 使用默认的哈希构建函数
    );

    // 添加节点
    UpstreamManager::upstream_add_server("order-service", "127.0.0.1:9091");
    UpstreamManager::upstream_add_server("order-service", "127.0.0.1:9092");
}