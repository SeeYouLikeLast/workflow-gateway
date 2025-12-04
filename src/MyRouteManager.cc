#include "MyRouteManager.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

using json = nlohmann::json;

MyRouteManager& MyRouteManager::instance() {
    static MyRouteManager ins;
    return ins;
}

void MyRouteManager::print_routes() const {
    fprintf(stdout, "Total routes: %zu\n", routes_.size());
    for (const auto &kv : routes_) {
        fprintf(stdout, "  %s -> %s\n", kv.first.c_str(), kv.second.c_str());
    }
}

bool MyRouteManager::reload() {
    std::ifstream f("config/routes.json");
    if (!f) return false;
    json j;
    try { f >> j; } catch(...) { return false; }

    // std::lock_guard<std::mutex> lock(mutex_);
    // 写锁：reload 时独占
    std::unique_lock<std::shared_mutex> lock(mutex_);
    routes_.clear();
    for (auto& [path, upstream] : j.items()) {
        routes_[path] = upstream;
    }
    spdlog::info("MyRouteManager reloaded, {} rules", routes_.size());
    // print_routes();
    return true;
}



std::string MyRouteManager::get_upstream(const std::string& path) const {
    // std::lock_guard<std::mutex> lock(mutex_);
    // 读锁：允许多线程并发读取，性能提升巨大
    std::shared_lock<std::shared_mutex> lock(mutex_);
    std::string clean_path = path.substr(0, path.find('?'));
    std::string best_match;
    for (const auto& kv : routes_) {
        if (clean_path.find(kv.first) == 0 && kv.first.size() > best_match.size()) {
            best_match = kv.first;
        }
    }
    if (best_match.empty()) return "";
    auto it = routes_.find(best_match);
    return it != routes_.end() ? it->second : "";
}