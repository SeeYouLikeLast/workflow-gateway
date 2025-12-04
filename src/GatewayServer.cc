#include "GatewayServer.h"
#include "MyRouteManager.h"
#include "RateLimiter.h"
#include <workflow/UpstreamManager.h>
#include <workflow/HttpUtil.h>
#include <spdlog/spdlog.h>

void gateway_process(WFHttpTask *client_task) {
    auto *req = client_task->get_req();
    auto *resp = client_task->get_resp();
    std::string path = req->get_request_uri();

    // 1. 路由查找 (记得应用之前的 shared_mutex 优化)
    std::string upstream_name = MyRouteManager::instance().get_upstream(path);
    if (upstream_name.empty()) {
        resp->set_status_code("404");
        return;
    }
    std::string url = "http://" + upstream_name + path;
    // 2. 创建 Redis 限流任务
    WFRedisTask *redis_task = RateLimiter::instance().create_limit_task(path);
    redis_task->set_callback([client_task, url](WFRedisTask *r_task) {
        
        // 检查 Redis 结果
        if (RateLimiter::instance().is_allowed(r_task)) {
            // === 允许通过：创建并执行 Proxy 任务 ===
            
            WFHttpTask *proxy = WFTaskFactory::create_http_task(url, 0, 0, nullptr);
            
            // 复制请求内容 (Method, Headers, Body)
            proxy->get_req()->set_method(client_task->get_req()->get_method());
            protocol::HttpHeaderCursor cursor(client_task->get_req());
            std::string name, value;
            while (cursor.next(name, value)) {
                proxy->get_req()->add_header_pair(name, value);
            }
            const void *body; size_t len;
            if (client_task->get_req()->get_parsed_body(&body, &len)) {
                proxy->get_req()->append_output_body_nocopy(body, len);
            }

            // 设置 Proxy 回调 (处理回包)
            proxy->set_callback([client_task, url](WFHttpTask *p_task) {
                if (p_task->get_state() == WFT_STATE_SUCCESS) {
                    // 搬运响应... (使用之前提供的优化代码，过滤 Header)
                    auto *p_resp = p_task->get_resp();
                    auto *c_resp = client_task->get_resp();
                    c_resp->set_status_code(p_resp->get_status_code());
                    c_resp->set_reason_phrase(p_resp->get_reason_phrase());
                    
                    protocol::HttpHeaderCursor resp_cursor(p_resp);
                    std::string h_name, h_val;
                    // 手动遍历上游响应头，并结合黑名单过滤机制来实现响应清洗与回包
                    while (resp_cursor.next(h_name, h_val)) {
                         if (h_name != "Content-Length" && h_name != "Transfer-Encoding" && 
                             h_name != "Content-Encoding" && h_name != "Connection")
                            c_resp->add_header_pair(h_name, h_val);
                    }
                    const void *b; size_t l;
                    if (p_resp->get_parsed_body(&b, &l)) c_resp->append_output_body(b, l);
                } else {
                    client_task->get_resp()->set_status_code("502");
                    client_task->get_resp()->append_output_body("Bad Gateway");
                }
            });

            // 【关键】将 Proxy 任务串联到当前 Series 的末尾
            // series_of(r_task) 获取的是正在运行的 Redis 任务所在的序列
            series_of(r_task)->push_back(proxy);

        } else {
            // === 被限流：直接返回 429 ===
            client_task->get_resp()->set_status_code("429");
            client_task->get_resp()->append_output_body("Too Many Requests");
        }
    });

    // 4. 将 Redis 任务加入到 client_task 的序列中执行
    series_of(client_task)->push_back(redis_task);
}