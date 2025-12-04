#include <workflow/WFFacilities.h>
#include <workflow/WFHttpServer.h>
#include <workflow/WFGlobal.h>
#include <signal.h>
#include <spdlog/spdlog.h>
#include "GatewayServer.h"
#include "MyUpstreamManager.h"
#include "MyRouteManager.h"

static WFFacilities::WaitGroup wait_group(1);

void sig_handler(int) { wait_group.done(); }

int main() {
    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);
    spdlog::set_level(spdlog::level::info);
    // WFGlobal::get_global_settings()->enable_telemetry = true;

    // 初始化上游服务
    init_upstreams();
    // 初始化路由表
    // MyRouteManager::instance().reload();
    // 启动网关
    WFHttpServer server(gateway_process);
    if (server.start(8888) == 0) {
        spdlog::info("Workflow Gateway started on :8888");
        spdlog::info("Metrics: http://127.0.0.1:8888/metrics");
        wait_group.wait();
        server.stop();
    } else {
        spdlog::error("Cannot start gateway");
        return -1;
    }
    return 0;
}