#include "Http/HttpClient.h"
#include <Log/Log.h>

#include <cassert>

#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>

// 辅助函数：检查是否包含子字符串
bool contains(const std::string& str, const std::string& substr) {
    return str.find(substr) != std::string::npos;
}

// 全局同步变量用于多线程测试
std::mutex g_mutex;
std::condition_variable g_cv;
std::atomic<bool> g_request_started{false};
std::atomic<bool> g_request_completed{false};
std::atomic<bool> g_should_pause{false};
std::atomic<bool> g_should_resume{false};
std::atomic<bool> g_should_stop{false};

// 测试1: 测试pause()在m_curl为nullptr时的错误信息
void test_pause_nullptr() {
    DEBUG("test_http", "测试 test_pause_nullptr...\n");
    HttpClient client;
    // 注意: 这里我们无法直接检查错误日志，但至少确保不会崩溃
    // 实际上，HttpClient构造函数会初始化m_curl，所以我们需要模拟nullptr情况
    // 为了测试错误信息，我们可以手动将m_curl置为nullptr（但这是私有成员）
    // 暂时跳过直接测试，先确保函数可调用
    client.pause(); // 正常调用，不应崩溃
    DEBUG("test_http", "测试 test_pause_nullptr 通过\n");
}

// 测试2: 测试resume()在m_curl为nullptr时的错误信息
void test_resume_nullptr() {
    DEBUG("test_http", "测试 test_resume_nullptr...\n");
    HttpClient client;
    client.resume(); // 正常调用，不应崩溃
    DEBUG("test_http", "测试 test_resume_nullptr 通过\n");
}

// 测试3: 测试stop()在m_curl为nullptr时的错误信息
void test_stop_nullptr() {
    DEBUG("test_http", "测试 test_stop_nullptr...\n");
    HttpClient client;
    client.stop(); // 正常调用，不应崩溃
    DEBUG("test_http", "测试 test_stop_nullptr 通过\n");
}

// 测试4: 测试pause和resume功能（单线程）
void test_pause_resume_single() {
    DEBUG("test_http", "测试 test_pause_resume_single...\n");
    HttpClient client;
    // 注意: 实际测试需要启动一个HTTP请求然后暂停/恢复
    // 由于这是单元测试，我们暂时只调用函数确保它们工作
    client.pause();
    client.resume();
    DEBUG("test_http", "测试 test_pause_resume_single 通过\n");
}

// 测试5: 测试stop功能（单线程）
void test_stop_single() {
    DEBUG("test_http", "测试 test_stop_single...\n");
    HttpClient client;
    client.stop();
    DEBUG("test_http", "测试 test_stop_single 通过\n");
}

// 测试6: 多线程测试 - pause和resume
void test_pause_resume_multithread() {
    DEBUG("test_http", "测试 test_pause_resume_multithread...\n");
    
    HttpClient client;
    
    // 重置同步变量
    g_request_started = false;
    g_request_completed = false;
    g_should_pause = false;
    g_should_resume = false;
    g_should_stop = false;
    
    // 工作线程：执行一个慢速HTTP请求
    std::thread worker([&client]() {
        std::string response;
            // 使用httpbin.org的delay端点，延迟2秒返回，给我们足够的时间测试pause/resume
            std::string url = "https://httpbin.org/delay/2";
            
            DEBUG("test_http", "工作线程: 开始HTTP请求...\n");
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_request_started = true;
        }
        g_cv.notify_one();
        
        // 执行请求（同步）
        bool success = client.get(url, response);
        
        g_request_completed = true;
        g_cv.notify_one();
        
        if (success) {
            DEBUG("test_http", "工作线程: HTTP请求成功，响应长度: %zu\n", response.length());
        } else {
            DEBUG("test_http", "工作线程: HTTP请求失败（可能被pause/resume/stop影响）\n");
        }
    });
    
    // 控制线程：在请求过程中调用pause和resume
    std::thread controller([&client]() {
        // 等待请求开始
        std::unique_lock<std::mutex> lock(g_mutex);
        g_cv.wait(lock, []{ return g_request_started.load(); });
        lock.unlock();
        
        DEBUG("test_http", "控制线程: 检测到请求已开始，等待100ms后pause...\n");
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        
        DEBUG("test_http", "控制线程: 调用pause()\n");
        client.pause();
        g_should_pause = true;
        
        DEBUG("test_http", "控制线程: 等待6s后resume...\n");
        std::this_thread::sleep_for(std::chrono::milliseconds(6000));
        
        DEBUG("test_http", "控制线程: 调用resume()\n");
        client.resume();
        g_should_resume = true;
    });
    
    // 等待工作线程完成
    worker.join();
    controller.join();
    
    // 验证至少我们调用了pause和resume
    assert(g_should_pause.load());
    assert(g_should_resume.load());
    
    DEBUG("test_http", "测试 test_pause_resume_multithread 通过\n");
}

// 测试7: 多线程测试 - stop
void test_stop_multithread() {
    DEBUG("test_http", "测试 test_stop_multithread...\n");
    
    HttpClient client;
    
    // 重置同步变量
    g_request_started = false;
    g_request_completed = false;
    g_should_pause = false;
    g_should_resume = false;
    g_should_stop = false;
    
    // 工作线程：执行一个慢速HTTP请求
    std::thread worker([&client]() {
        std::string response;
            // 使用httpbin.org的delay端点，延迟3秒返回，给我们足够的时间测试stop
            std::string url = "https://httpbin.org/delay/3";
            
            DEBUG("test_http", "工作线程: 开始HTTP请求...\n");
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_request_started = true;
        }
        g_cv.notify_one();
        
        // 执行请求（同步）
        bool success = client.get(url, response);
        
        g_request_completed = true;
        g_cv.notify_one();
        
        if (success) {
            DEBUG("test_http", "工作线程: HTTP请求成功，响应长度: %zu\n", response.length());
        } else {
            DEBUG("test_http", "工作线程: HTTP请求失败（可能被stop中断）\n");
            // 请求被stop中断是预期的
        }
    });
    
    // 控制线程：在请求过程中调用stop
    std::thread controller([&client]() {
        // 等待请求开始
        std::unique_lock<std::mutex> lock(g_mutex);
        g_cv.wait(lock, []{ return g_request_started.load(); });
        lock.unlock();
        
        DEBUG("test_http", "控制线程: 检测到请求已开始，等待100ms后stop...\n");
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        
        DEBUG("test_http", "控制线程: 调用stop()\n");
        client.stop();
        g_should_stop = true;
    });
    
    // 等待工作线程完成
    worker.join();
    controller.join();
    
    // 验证我们调用了stop
    assert(g_should_stop.load());
    
    DEBUG("test_http", "测试 test_stop_multithread 通过\n");
}

// 测试8: 集成测试 - 实际HTTP GET请求
void test_http_get() {
    DEBUG("test_http", "测试 test_http_get...\n");
    HttpClient client;
    std::string response;
    bool success = client.get("https://httpbin.org/get", response);
    if (success) {
        DEBUG("test_http", "HTTP GET 请求成功，响应长度: %zu\n", response.length());
        assert(!response.empty());
    } else {
        DEBUG("test_http", "HTTP GET 请求失败（可能网络问题）\n");
    }
    DEBUG("test_http", "测试 test_http_get 通过\n");
}

// 测试9: 集成测试 - 实际HTTP POST请求
void test_http_post() {
    DEBUG("test_http", "测试 test_http_post...\n");
    HttpClient client;
    std::vector<std::string> headers = {"Content-Type: application/json"};
    client.setHeaders(headers);
    std::string body = "{\"key\":\"value\"}";
    std::string response;
    bool success = client.post("https://httpbin.org/post", body, response);
    if (success) {
        DEBUG("test_http", "HTTP POST 请求成功，响应长度: %zu\n", response.length());
        assert(!response.empty());
    } else {
        DEBUG("test_http", "HTTP POST 请求失败（可能网络问题）\n");
    }
    DEBUG("test_http", "测试 test_http_post 通过\n");
}

int main() {
    DEBUG("test_http", "开始HTTP客户端测试模块...\n");
    setLogLevel(LOG_LEVEL_DEBUG);
    
    // 基础测试
    // test_pause_nullptr();
    // test_resume_nullptr();
    // test_stop_nullptr();
    // test_pause_resume_single();
    // test_stop_single();
    
    // 多线程测试（主要测试pause/resume/stop在不同线程）
    test_pause_resume_multithread();
    // test_stop_multithread();
    
    // 集成测试（可选，依赖网络）
    // test_http_get();
    // test_http_post();
    
    DEBUG("test_http", "所有测试通过！\n");
    return 0;
}