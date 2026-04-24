#include "HLSClientImpl.h"
#include <Log/Log.h>

#include <cassert>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>

static const std::string TEST_URL =
    "https://test-streams.mux.dev/x36xhzz/x36xhzz.m3u8";

// 辅助函数：等待条件变量超时
bool wait_for_condition(std::atomic<bool>& condition, int timeout_ms = 2000) {
    auto start = std::chrono::steady_clock::now();
    while (!condition.load()) {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count();
        if (elapsed > timeout_ms) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

// 全局同步变量用于测试状态变化
std::mutex g_test_mutex;
std::condition_variable g_test_cv;
std::atomic<bool> g_client_initialized{false};
std::atomic<bool> g_client_playing{false};
std::atomic<bool> g_client_paused{false};
std::atomic<bool> g_client_stopped{false};
std::atomic<bool> g_client_seeking{false};

// 测试1: 测试构造函数和析构函数
void test_constructor_destructor() {
    DEBUG("test_hlsclientimpl", "测试 test_constructor_destructor...\n");
    {
        HLSClientImpl client;
        // 构造函数应该启动主事件循环线程
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        // 不应该崩溃
    }
    // 析构函数应该清理资源
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // 给析构函数足够时间清理
    DEBUG("test_hlsclientimpl", "测试 test_constructor_destructor 通过\n");
}

// 测试2: 测试init方法
void test_init() {
    DEBUG("test_hlsclientimpl", "测试 test_init...\n");

    HLSClientImpl client;

    // 重置状态
    g_client_initialized = false;

    // 启动一个监控线程来检测状态变化
    std::thread monitor([&client]() {
        // 简化的监控，实际项目中可能需要更复杂的状态检测
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        g_client_initialized = true;
    });

    client.init(TEST_URL);

    // 给一些时间让初始化事件被处理
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    monitor.join();

    // 初始化后应该启动了工作线程
    // 注意：我们无法直接访问私有成员，所以只确保不会崩溃
    DEBUG("test_hlsclientimpl", "测试 test_init 通过\n");
}

// 测试3: 测试play方法
void test_play() {
    DEBUG("test_hlsclientimpl", "测试 test_play...\n");

    HLSClientImpl client;

    // 先初始化
    client.init(TEST_URL);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 重置状态
    g_client_playing = false;

    // 调用play
    client.play();

    // 给一些时间让事件被处理
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // 不应该崩溃
    DEBUG("test_hlsclientimpl", "测试 test_play 通过\n");
}

// 测试4: 测试pause方法
void test_pause() {
    DEBUG("test_hlsclientimpl", "测试 test_pause...\n");

    HLSClientImpl client;

    // 先初始化
    client.init(TEST_URL);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 重置状态
    g_client_paused = false;

    // 先play再pause
    client.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 调用pause
    client.pause();

    // 给一些时间让事件被处理
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // 不应该崩溃
    DEBUG("test_hlsclientimpl", "测试 test_pause 通过\n");
}

// 测试5: 测试seek方法
void test_seek() {
    DEBUG("test_hlsclientimpl", "测试 test_seek...\n");

    HLSClientImpl client;

    // 先初始化
    client.init(TEST_URL);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 重置状态
    g_client_seeking = false;

    // 先play
    client.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 跳转到5000毫秒位置
    client.seek(5000);

    // 给一些时间让事件被处理
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // 不应该崩溃
    DEBUG("test_hlsclientimpl", "测试 test_seek 通过\n");
}

// 测试6: 测试stop方法
void test_stop() {
    DEBUG("test_hlsclientimpl", "测试 test_stop...\n");

    HLSClientImpl client;

    // 先初始化
    client.init(TEST_URL);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 重置状态
    g_client_stopped = false;

    // 先play
    client.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 调用stop
    client.stop();

    // 给一些时间让事件被处理
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // stop后应该停止线程
    // 注意：我们无法直接检查，但确保不会崩溃
    DEBUG("test_hlsclientimpl", "测试 test_stop 通过\n");
}

// 测试7: 测试resume方法
void test_resume() {
    DEBUG("test_hlsclientimpl", "测试 test_resume...\n");

    HLSClientImpl client;

    // 先初始化
    client.init(TEST_URL);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // play然后pause
    client.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    client.pause();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 调用resume
    client.resume();

    // 给一些时间让事件被处理
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // 不应该崩溃
    DEBUG("test_hlsclientimpl", "测试 test_resume 通过\n");
}

// 测试8: 测试完整的播放流程
void test_full_playback_sequence() {
    DEBUG("test_hlsclientimpl", "测试 test_full_playback_sequence...\n");

    HLSClientImpl client;

    // 完整的播放流程
    client.init(TEST_URL);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    client.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    client.pause();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    client.resume();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    client.seek(10000); // 跳转到10秒位置
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    client.stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 不应该崩溃
    DEBUG("test_hlsclientimpl", "测试 test_full_playback_sequence 通过\n");
}

// 测试9: 测试多次初始化
void test_multiple_init() {
    DEBUG("test_hlsclientimpl", "测试 test_multiple_init...\n");

    HLSClientImpl client;
    std::string test_url1 = "http://example.com/test1.m3u8";
    std::string test_url2 = "http://example.com/test2.m3u8";

    // 第一次初始化
    client.init(test_url1);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 第二次初始化（应该覆盖第一次）
    client.init(test_url2);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 不应该崩溃
    DEBUG("test_hlsclientimpl", "测试 test_multiple_init 通过\n");
}

// 测试10: 测试状态机转换
void test_state_transitions() {
    DEBUG("test_hlsclientimpl", "测试 test_state_transitions...\n");

    HLSClientImpl client;

    // 测试各种状态转换
    client.init(TEST_URL);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    // 尝试在不合适的状态下调用方法
    // 这些调用应该被安全地处理（忽略或返回错误）
    client.pause(); // 可能被忽略，因为不在Playing状态
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    client.resume(); // 可能被忽略，因为不在Paused状态
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    client.seek(5000); // 可能被忽略，因为不在Playing状态
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // 现在正常播放
    client.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 再次调用play（应该被安全处理）
    client.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    client.stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 停止后再次调用方法
    client.play(); // 应该被安全处理
    client.pause(); // 应该被安全处理
    client.resume(); // 应该被安全处理

    // 不应该崩溃
    DEBUG("test_hlsclientimpl", "测试 test_state_transitions 通过\n");
}

// 测试11: 通过 OnStreamCallback 持续下载 TS 切片并保存到本地文件
// 测试 pause/resume/stop 功能
void test_ts_download_to_file() {
    DEBUG("test_hlsclientimpl", "\n========================================\n");
    DEBUG("test_hlsclientimpl", "测试 test_ts_download_to_file\n");
    DEBUG("test_hlsclientimpl",
          "持续下载 TS 切片，测试 pause / resume / stop 功能\n");
    DEBUG("test_hlsclientimpl", "========================================\n");

    const std::string output_file = "downloaded.ts";
    std::remove(output_file.c_str());

    FILE *fp = fopen(output_file.c_str(), "wb");
    assert(fp != nullptr);

    // 跟踪下载状态
    std::atomic<size_t> total_bytes{0};
    std::atomic<size_t> callback_count{0};
    std::atomic<bool> media_parsed{false};
    std::atomic<bool> download_ended{false};
    std::mutex notify_mutex;
    std::condition_variable notify_cv;

    DEBUG("test_hlsclientimpl", "创建 HLSClientImpl 实例...\n");

    {
        HLSClientImpl client;

        // 设置消息回调：监听 MediaParsed 和 Ended 事件
        client.setMessageCallback(
            [&](const HLSMessageType type, const std::string &msg) {
                if (type == HLSMessageType::MediaParsed) {
                    DEBUG("test_hlsclientimpl",
                          "收到 MediaParsed 消息，开始下载切片\n");
                    media_parsed = true;
                    notify_cv.notify_one();
                } else if (type == HLSMessageType::Ended) {
                    DEBUG("test_hlsclientimpl",
                          "收到 Ended 消息，所有切片下载完成\n");
                    download_ended = true;
                    notify_cv.notify_one();
                }
            });

        // 设置流回调：将 TS 数据写入文件
        client.setStreamCallback(
            [&](const char *data, size_t size) -> size_t {
                size_t written = fwrite(data, 1, size, fp);
                total_bytes.fetch_add(written);
                callback_count.fetch_add(1);
                return written;
            });

        // ===== 步骤1: init (无须等待) =====
        DEBUG("test_hlsclientimpl", "步骤1: init...\n");
        client.init(TEST_URL);

        // ===== 步骤2: play 开始下载解析 M3U8 并下载切片 =====
        DEBUG("test_hlsclientimpl", "步骤2: play...\n");
        client.play();

        // 等待 M3U8 解析完成（MediaParsed），最多等 10 秒
        {
            std::unique_lock<std::mutex> lock(notify_mutex);
            if (notify_cv.wait_for(lock, std::chrono::seconds(10),
                                   [&]() { return media_parsed.load(); })) {
                DEBUG("test_hlsclientimpl", "M3U8 解析完成\n");
            } else {
                DEBUG("test_hlsclientimpl",
                      "警告: 等待 MediaParsed 超时，可能无切片下载\n");
            }
        }

        // 等待收到一些数据（确保切片正在下载）
        int wait_data = 0;
        while (total_bytes.load() < 1024 * 100 && wait_data < 8) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            wait_data++;
        }
        size_t bytes_before_pause = total_bytes.load();
        DEBUG("test_hlsclientimpl",
              "切片开始下载，已接收 %zu bytes\n", bytes_before_pause);
        assert(bytes_before_pause > 0 && "未收到任何 TS 数据");

        // ===== 步骤3: 测试 pause =====
        DEBUG("test_hlsclientimpl",
              "步骤3: pause...（当前 %zu bytes）\n", bytes_before_pause);
        client.pause();
        std::this_thread::sleep_for(std::chrono::seconds(2));

        size_t bytes_after_pause = total_bytes.load();
        size_t pause_increase = bytes_after_pause - bytes_before_pause;
        DEBUG("test_hlsclientimpl",
              "暂停 2 秒后: %zu bytes（增加 %zu bytes）\n",
              bytes_after_pause, pause_increase);

        // ===== 步骤4: 测试 resume =====
        DEBUG("test_hlsclientimpl", "步骤4: resume...\n");
        client.resume();
        std::this_thread::sleep_for(std::chrono::seconds(3));

        size_t bytes_after_resume = total_bytes.load();
        size_t resume_increase = bytes_after_resume - bytes_after_pause;
        DEBUG("test_hlsclientimpl",
              "恢复 3 秒后: %zu bytes（增加 %zu bytes）\n",
              bytes_after_resume, resume_increase);

        // resume 后应该明显有更多数据
        assert(resume_increase > 0 && "resume 后未收到新数据");

        // ===== 步骤5: 测试 stop =====
        DEBUG("test_hlsclientimpl", "步骤5: stop...\n");
        client.stop();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        size_t bytes_after_stop = total_bytes.load();
        size_t stop_increase = bytes_after_stop - bytes_after_resume;
        DEBUG("test_hlsclientimpl",
              "停止后: %zu bytes（停止后增加 %zu bytes）\n",
              bytes_after_stop, stop_increase);
    }

    fclose(fp);

    // 验证结果
    FILE *check_fp = fopen(output_file.c_str(), "rb");
    assert(check_fp != nullptr);
    fseek(check_fp, 0, SEEK_END);
    long file_size = ftell(check_fp);
    fclose(check_fp);

    DEBUG("test_hlsclientimpl", "\n========== 测试结果 ==========\n");
    DEBUG("test_hlsclientimpl", "  回调被调用次数: %zu\n",
          callback_count.load());
    DEBUG("test_hlsclientimpl", "  累计写入字节数: %zu\n",
          total_bytes.load());
    DEBUG("test_hlsclientimpl", "  文件实际大小:   %ld bytes (%.2f KB)\n",
          file_size, file_size / 1024.0);
    DEBUG("test_hlsclientimpl", "  输出文件路径:   %s\n",
          output_file.c_str());
    DEBUG("test_hlsclientimpl", "===============================\n");

    assert(file_size > 0 && "输出文件为空");
    assert(total_bytes.load() > 0 && "未收到任何 TS 数据");

    DEBUG("test_hlsclientimpl", "测试 test_ts_download_to_file 通过 ✓\n");
}

// 主测试函数
int main() {
    DEBUG("test_hlsclientimpl", "\n========================================\n");
    DEBUG("test_hlsclientimpl", "HLSClientImpl 测试模块\n");
    DEBUG("test_hlsclientimpl", "========================================\n");
    setLogLevel(LOG_LEVEL_DEBUG);

    try {
        // 基本功能测试
        // test_constructor_destructor();
        // test_init();
        // test_play();
        // test_pause();
        // test_seek();
        // test_stop();
        // test_resume();

        // // 集成测试
        // test_full_playback_sequence();
        // test_multiple_init();
        // test_state_transitions();

        // 新增：通过 OnStreamCallback 持续下载 TS 切片并保存到本地文件
        test_ts_download_to_file();

        DEBUG("test_hlsclientimpl", "\n========================================\n");
        DEBUG("test_hlsclientimpl", "所有测试通过 ✓\n");
        DEBUG("test_hlsclientimpl", "========================================\n");
        return 0;
    } catch (const std::exception& e) {
        ERROR("test_hlsclientimpl", "测试失败，异常: %s\n", e.what());
        return 1;
    } catch (...) {
        ERROR("test_hlsclientimpl", "测试失败，未知异常\n");
        return 1;
    }
}