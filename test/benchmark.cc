#include <workflow/WFTaskFactory.h>
#include <workflow/WFFacilities.h>
#include <workflow/HttpUtil.h>
#include <atomic>
#include <vector>
#include <string>
#include <sys/time.h>
#include <iostream>

// --- 配置区域 ---
const int CONCURRENCY = 100;     // 并发数 (模拟多少个同时在线用户)
const int REQUESTS_PER_CONN = 1000; // 每个并发连接发送多少个请求
const char *URL = "http://127.0.0.1:8888/user/info"; // 网关地址
// ----------------

std::atomic<long> success_count{0};
std::atomic<long> fail_count{0};
WFFacilities::WaitGroup wait_group(CONCURRENCY); // 等待所有并发流结束

// 获取当前微秒时间戳
long get_current_time() {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000000 + tv.tv_usec;
}

void benchmark_callback(WFHttpTask *task) {
    if (task->get_state() == WFT_STATE_SUCCESS) {
        success_count++;
    } else {
        fail_count++;
        // 打印错误方便调试
        // fprintf(stderr, "Req failed. State: %d, Error: %d\n", task->get_state(), task->get_error());
    }

    // 也就是 user_data，我们在创建任务时传进来的 int* 计数器
    int *left = (int *)task->user_data;
    (*left)--;

    if (*left > 0) {
        // 如果还有剩余请求，继续发下一个（保持并发度）
        WFHttpTask *next = WFTaskFactory::create_http_task(URL, 0, 0, benchmark_callback);
        next->user_data = left; // 传递计数器
        series_of(task)->push_back(next);
    } else {
        // 该并发流任务完成
        delete left;
        wait_group.done();
    }
}

int main() {
    std::cout << "Start benchmarking " << URL << " ..." << std::endl;
    std::cout << "Concurrency: " << CONCURRENCY << ", Total Requests: " << CONCURRENCY * REQUESTS_PER_CONN << std::endl;

    long start_time = get_current_time();

    // 启动 CONCURRENCY 条并行任务链
    for (int i = 0; i < CONCURRENCY; ++i) {
        int *left = new int(REQUESTS_PER_CONN); // 动态分配计数器
        WFHttpTask *task = WFTaskFactory::create_http_task(URL, 0, 0, benchmark_callback);
        task->user_data = left;
        task->start();
    }

    wait_group.wait(); // 等待所有请求完成

    long end_time = get_current_time();
    double total_time_sec = (end_time - start_time) / 1000000.0;
    long total_requests = success_count + fail_count;

    std::cout << "--- Benchmark Report ---" << std::endl;
    std::cout << "Time taken:   " << total_time_sec << " s" << std::endl;
    std::cout << "Total Req:    " << total_requests << std::endl;
    std::cout << "Success:      " << success_count << std::endl;
    std::cout << "Failed:       " << fail_count << std::endl;
    std::cout << "QPS:          " << total_requests / total_time_sec << " (Requests/sec)" << std::endl;
    std::cout << "Avg Latency:  " << (total_time_sec * 1000000 / total_requests) << " us" << std::endl;

    return 0;
}
