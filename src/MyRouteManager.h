#pragma once
#include <string>
#include <unordered_map>
#include <mutex>
#include <shared_mutex>

class MyRouteManager {
public:
    static MyRouteManager& instance();
    std::string get_upstream(const std::string& path) const;
    bool reload();  // 热更新
    void print_routes() const;
private:
    MyRouteManager() {  reload();   }
    // 互斥锁 std::mutex  意味着哪怕你有 100 个并发，到了这里也被强制排队，变成了 1 个并发
    // mutable std::mutex mutex_;
    // 读写锁 std::shared_mutex 允许多个读并发，写时独占
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, std::string> routes_;
};