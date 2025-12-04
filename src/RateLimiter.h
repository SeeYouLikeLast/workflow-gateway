#pragma once
#include <workflow/WFTaskFactory.h>
#include <string>
#include <mutex>

class RateLimiter {
public:
    static RateLimiter& instance();
    // 同步等待
    // bool acquire(const std::string& key);  // 返回是否允许通过
    WFRedisTask *create_limit_task(const std::string& key);
    bool is_allowed(WFRedisTask *task);
private:
    RateLimiter();
    std::string redis_url_;
    int capacity_;
    int rate_;
    std::mutex mutex_;
};
