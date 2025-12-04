#include <workflow/WFHttpServer.h>
#include <workflow/HttpUtil.h>
#include <string>

// 预先准备好 Body，避免每次动态拼接 string (这也是优化)
static const std::string BODY_8081 = "Hello from 8081";
static const std::string BODY_8082 = "Hello from 8082";

void process(WFHttpTask *task, int port) {
    // 【关键】绝对不要写 std::cout 或 printf
    // 【关键】也不要做复杂的计算
    
    // 设置 Header
    task->get_resp()->set_header_pair("Content-Type", "text/plain");
    
    // 零拷贝直接赋值 (这也是优化)
    if (port == 8081)
        task->get_resp()->append_output_body_nocopy(BODY_8081.c_str(), BODY_8081.size());
    else
        task->get_resp()->append_output_body_nocopy(BODY_8082.c_str(), BODY_8082.size());
}

int main() {
    // 同样启动两个 server
    WFHttpServer server1([](WFHttpTask *task) { process(task, 8081); });
    WFHttpServer server2([](WFHttpTask *task) { process(task, 8082); });

    if (server1.start(8081) == 0 && server2.start(8082) == 0) {
        // 只在启动时打印一次
        puts("High Performance Mock Backend started (8081 & 8082). Press Enter to stop.");
        getchar();
        server1.stop();
        server2.stop();
    }
    return 0;
}
