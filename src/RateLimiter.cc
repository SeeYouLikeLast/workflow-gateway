#include "RateLimiter.h"
#include <workflow/Workflow.h>
#include <workflow/WFFacilities.h>
#include <spdlog/spdlog.h>
#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

RateLimiter::RateLimiter() {
    std::ifstream f("config/gateway.json");
    if (f.good()) {
        try {
            json conf = json::parse(f);
            redis_url_ = conf.value("redis_url", "redis://127.0.0.1:6379");
            int qps = conf.value("limit_qps", 100000);
            capacity_ = rate_ = qps;
        } catch (...) {
            spdlog::error("Config parsing failed, using default.");
        }
    } else {
        spdlog::warn("config/gateway.json not found, using default 10w qps.");
    }
}

RateLimiter& RateLimiter::instance() {
    static RateLimiter ins;
    return ins;
}

// Redis Lua 令牌桶脚本（原子性）
static const char* lua_script = R"(
local tokens_key = KEYS[1]
local timestamp_key = KEYS[2]
local rate = tonumber(ARGV[1])
local capacity = tonumber(ARGV[2])
local now = tonumber(ARGV[3])
local remaining = redis.call('get', tokens_key)
if not remaining then
    remaining = capacity
    redis.call('set', tokens_key, capacity)
    redis.call('set', timestamp_key, now)
    redis.call('expire', tokens_key, 120)
    redis.call('expire', timestamp_key, 120)
end
remaining = math.min(capacity, tonumber(remaining) + (now - tonumber(redis.call('get', timestamp_key) or now)) * rate)
redis.call('set', timestamp_key, now)
if remaining >= 1 then
    redis.call('decr', tokens_key)
    return 1
else
    return 0
end
)";

WFRedisTask *RateLimiter::create_limit_task(const std::string& key) {
    // 创建任务但不 start，交给 GatewayServer 放入 Series
    auto *task = WFTaskFactory::create_redis_task(redis_url_, 0, nullptr);
    
    std::string tk = "rate:" + key;
    std::string ts = tk + ":ts";

    task->get_req()->set_request("EVAL", {
        lua_script, "2", tk, ts,
        std::to_string(rate_), std::to_string(capacity_),
        std::to_string(time(nullptr))
    });

    return task;
}

bool RateLimiter::is_allowed(WFRedisTask *task) {
    protocol::RedisValue value;
    task->get_resp()->get_result(value);
    // Lua 脚本返回 1 表示允许，0 表示拒绝
    if (value.is_int() && value.int_value() == 1) {
        return true;
    }
    return false;
}

// 同步等待
// bool RateLimiter::acquire(const std::string& key) {
//     auto* task = WFTaskFactory::create_redis_task(redis_url_, 0, nullptr);
//     std::string tk = "rate:" + key;
//     std::string ts = tk + ":ts";
// 
//     task->get_req()->set_request("EVAL", {
//         lua_script, "2", tk, ts,
//         std::to_string(rate_), std::to_string(capacity_),
//         std::to_string(time(nullptr))
//     });
// 
//     WFFacilities::WaitGroup wg(1);
//     bool allowed = false;
// 
//     task->set_callback([&wg, &allowed](WFRedisTask* t) {
//         protocol::RedisValue value;
//         t->get_resp()->get_result(value);  // 必须传参数！
// 
//         if (value.is_int() && value.int_value() == 1) {
//             allowed = true;
//         }
//         wg.done();
//     });
// 
//     task->start();
//     // create_redis_task是一个独立的、崭新的任务，还不属于任何 Series（串行流）
//     // 当你调用 series_of(task) 时，试图去获取它的父序列，结果拿到的是 NULL（空指针）
//     // 对空指针调用 ->start()，直接触发 Segfault (核心已转储)
//     // series_of(task)->start();
//     wg.wait();
//     return allowed;
// }