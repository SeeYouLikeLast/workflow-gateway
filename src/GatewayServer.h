// include/GatewayServer.h
#pragma once

#include <workflow/WFHttpServer.h>
#include <workflow/WFTaskFactory.h>
#include <string>

// 网关的核心处理函数（所有请求都会走到这里）
void gateway_process(WFHttpTask *client_task);

/**
 * 启动网关主函数
 * @param port          监听端口（来自 gateway.json）
 * @param config_dir    配置目录，用于热更新
 * @return              是否启动成功
 */
bool start_gateway(int port, const std::string& config_dir = "./config");
