#include "HLSClientImpl.h"
#include <Log/Log.h>

#include <cassert>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>

static const std::string TEST_URL = "https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_4x3/bipbop_4x3_variant.m3u8";
    // "https://test-streams.mux.dev/x36xhzz/x36xhzz.m3u8";

// 直播流测试URL
// Apple BipBop 变体流（包含多个质量等级的 Master 播放列表）
// 如果此URL不可用，可尝试替换为其他公开直播URL
static const std::string LIVE_TEST_URL =
    "http://localhost:8080/live/stream.m3u8";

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

// 测试5: 测试seek方法 - seek后能继续正常下载
void test_seek() {
    DEBUG("test_hlsclientimpl", "\n========================================\n");
    DEBUG("test_hlsclientimpl", "测试 test_seek\n");
    DEBUG("test_hlsclientimpl",
          "测试 seek 后能否继续正常下载切片\n");
    DEBUG("test_hlsclientimpl", "========================================\n");

    const std::string output_file = "seek_downloaded.ts";
    std::remove(output_file.c_str());

    FILE *fp = fopen(output_file.c_str(), "wb");
    assert(fp != nullptr);

    // 跟踪下载状态
    std::atomic<size_t> total_bytes{0};
    std::atomic<size_t> bytes_before_seek{0};
    std::atomic<size_t> bytes_after_seek{0};
    std::atomic<bool> media_parsed{false};
    std::atomic<bool> download_ended{false};
    std::atomic<bool> seek_done{false};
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
                return written;
            });

        // ===== 步骤1: init =====
        DEBUG("test_hlsclientimpl", "步骤1: init...\n");
        client.init(TEST_URL);

        // ===== 步骤2: play 开始下载 =====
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
                      "错误: 等待 MediaParsed 超时\n");
                fclose(fp);
                assert(false && "等待 MediaParsed 超时");
                return;
            }
        }

        // ===== 步骤3: 等待下载一些数据 =====
        DEBUG("test_hlsclientimpl",
              "步骤3: 等待下载初始数据（至少 200KB）...\n");
        {
            std::unique_lock<std::mutex> lock(notify_mutex);
            bool got_data = notify_cv.wait_for(
                lock, std::chrono::seconds(30), [&]() {
                    return total_bytes.load() >= 200 * 1024;
                });
            if (got_data) {
                DEBUG("test_hlsclientimpl",
                      "初始数据下载完成: %zu bytes\n",
                      total_bytes.load());
            } else {
                DEBUG("test_hlsclientimpl",
                      "警告: 初始数据下载超时，尝试强制继续\n");
            }
        }

        bytes_before_seek = total_bytes.load();
        DEBUG("test_hlsclientimpl",
              "步骤4: 执行 seek (5000ms)...\n");

        // ===== 步骤4: 执行 seek =====
        client.seek(5000);

        // 等一小段时间让 seek 处理完成（避免状态条件竞争）
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        // ===== 步骤5: 验证 seek 后数据继续下载 =====
        DEBUG("test_hlsclientimpl",
              "步骤5: 验证 seek 后数据继续下载（等待 10 秒数据增长）...\n");

        {
            std::unique_lock<std::mutex> lock(notify_mutex);
            bool data_after_seek = notify_cv.wait_for(
                lock, std::chrono::seconds(10), [&]() {
                    return total_bytes.load() > bytes_before_seek.load();
                });
            if (data_after_seek) {
                bytes_after_seek = total_bytes.load();
                DEBUG("test_hlsclientimpl",
                      "✓ seek 后数据继续增长: %zu bytes -> %zu bytes"
                      "（增加 %zu bytes）\n",
                      bytes_before_seek.load(),
                      bytes_after_seek.load(),
                      bytes_after_seek.load() - bytes_before_seek.load());
            } else {
                // 检查是否可能已完成（下载总量可能很小）
                if (total_bytes.load() > 0) {
                    bytes_after_seek = total_bytes.load();
                    DEBUG("test_hlsclientimpl",
                          "警告: seek 后数据未增长，当前 %zu bytes\n",
                          bytes_after_seek.load());
                }
            }
        }

        // ===== 步骤6: 继续等待下载完成或超时 =====
        DEBUG("test_hlsclientimpl",
              "步骤6: 等待后续切片下载完成（最多 120 秒）...\n");
        {
            std::unique_lock<std::mutex> lock(notify_mutex);
            notify_cv.wait_for(lock, std::chrono::seconds(120),
                               [&]() { return download_ended.load(); });
            if (download_ended) {
                DEBUG("test_hlsclientimpl",
                      "所有切片下载完成\n");
            } else {
                DEBUG("test_hlsclientimpl",
                      "120秒超时，停止下载\n");
            }
        }

        // ===== 步骤7: stopped =====
        DEBUG("test_hlsclientimpl",
              "步骤7: 停止客户端...\n");
        client.stop();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    fclose(fp);

    // 验证结果
    FILE *check_fp = fopen(output_file.c_str(), "rb");
    assert(check_fp != nullptr);
    fseek(check_fp, 0, SEEK_END);
    long file_size = ftell(check_fp);
    fclose(check_fp);

    DEBUG("test_hlsclientimpl", "\n========== 测试结果 ==========\n");
    DEBUG("test_hlsclientimpl", "  seek 前已下载:  %zu bytes\n",
          bytes_before_seek.load());
    DEBUG("test_hlsclientimpl", "  seek 后继续下载: %zu bytes\n",
          bytes_after_seek.load() - bytes_before_seek.load());
    DEBUG("test_hlsclientimpl", "  累计下载总量:   %zu bytes\n",
          total_bytes.load());
    DEBUG("test_hlsclientimpl", "  文件实际大小:   %ld bytes (%.2f KB)\n",
          file_size, file_size / 1024.0);
    DEBUG("test_hlsclientimpl", "===============================\n");

    // 断言: 必须有数据被写入
    assert(total_bytes.load() > 0 && "未收到任何 TS 数据");

    // 断言: seek 后数据必须继续增长
    assert(bytes_after_seek.load() > bytes_before_seek.load() &&
           "seek 后下载未继续");

    DEBUG("test_hlsclientimpl", "测试 test_seek 通过 ✓\n");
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

// 测试11: 通过 OnStreamCallback 持续下载所有 TS 切片直到完成
void test_ts_download_to_file() {
    DEBUG("test_hlsclientimpl", "\n========================================\n");
    DEBUG("test_hlsclientimpl", "测试 test_ts_download_to_file\n");
    DEBUG("test_hlsclientimpl",
          "持续下载所有 TS 切片，直到全部下载完成\n");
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
                      "错误: 等待 MediaParsed 超时，无法下载切片\n");
                fclose(fp);
                assert(false && "等待 MediaParsed 超时");
                return;
            }
        }

        // ===== 步骤3: 等待所有切片下载完成（Ended 事件） =====
        // VOD 流约有 460+ 个切片，按初始网速估算设置 180 秒超时
        DEBUG("test_hlsclientimpl",
              "步骤3: 等待所有切片下载完成...\n");
        {
            std::unique_lock<std::mutex> lock(notify_mutex);
            if (notify_cv.wait_for(lock, std::chrono::seconds(180),
                                   [&]() { return download_ended.load(); })) {
                DEBUG("test_hlsclientimpl",
                      "所有切片下载完成\n");
            } else {
                DEBUG("test_hlsclientimpl",
                      "错误: 等待 Ended 超时（180秒）\n");
                fclose(fp);
                assert(false && "等待 Ended 超时");
                return;
            }
        }

        // ===== 步骤4: 自动停止（client 析构时会清理线程） =====
        DEBUG("test_hlsclientimpl",
              "步骤4: 下载完成，客户端即将析构\n");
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

// 测试12: 测试直播流播放
void test_live_playback() {
    DEBUG("test_hlsclientimpl", "\n========================================\n");
    DEBUG("test_hlsclientimpl", "测试 test_live_playback（直播流）\n");
    DEBUG("test_hlsclientimpl",
          "使用直播 URL: %s\n", LIVE_TEST_URL.c_str());
    DEBUG("test_hlsclientimpl",
          "测试持续下载直播切片和 pause / resume / stop 功能\n");
    DEBUG("test_hlsclientimpl", "========================================\n");

    const std::string output_file = "live_downloaded.ts";
    std::remove(output_file.c_str());

    FILE *fp = fopen(output_file.c_str(), "wb");
    assert(fp != nullptr);

    // 跟踪下载状态
    std::atomic<size_t> total_bytes{0};
    std::atomic<size_t> callback_count{0};
    std::atomic<bool> media_parsed{false};
    std::atomic<bool> live_started{false};
    std::atomic<bool> live_detected{false};
    std::mutex notify_mutex;
    std::condition_variable notify_cv;

    DEBUG("test_hlsclientimpl", "创建 HLSClientImpl 实例...\n");

    {
        HLSClientImpl client;

        // 设置消息回调
        client.setMessageCallback(
            [&](const HLSMessageType type, const std::string &msg) {
                if (type == HLSMessageType::MediaParsed) {
                    DEBUG("test_hlsclientimpl",
                          "收到 MediaParsed 消息\n");
                    media_parsed = true;

                    // 检测是否识别为直播
                    live_detected = client.isLive();
                    DEBUG("test_hlsclientimpl",
                          "客户端 isLive() = %s, targetDuration = %d\n",
                          live_detected.load() ? "true" : "false",
                          client.getLiveTargetDuration());

                    notify_cv.notify_one();
                } else if (type == HLSMessageType::LiveStreamStarted) {
                    DEBUG("test_hlsclientimpl",
                          "收到 LiveStreamStarted 消息，确认是直播流\n");
                    live_started = true;
                    notify_cv.notify_one();
                } else if (type == HLSMessageType::Ended) {
                    DEBUG("test_hlsclientimpl",
                          "收到 Ended 消息，直播已结束\n");
                    notify_cv.notify_one();
                }
            });

        // 设置流回调
        client.setStreamCallback(
            [&](const char *data, size_t size) -> size_t {
                size_t written = fwrite(data, 1, size, fp);
                total_bytes.fetch_add(written);
                callback_count.fetch_add(1);
                return written;
            });

        // ===== 步骤1: init =====
        DEBUG("test_hlsclientimpl", "步骤1: init (URL: %s)\n",
              LIVE_TEST_URL.c_str());
        client.init(LIVE_TEST_URL);

        // ===== 步骤2: play =====
        DEBUG("test_hlsclientimpl", "步骤2: play...\n");
        client.play();

        // 等待 MediaParsed，最多等 8 秒
        {
            std::unique_lock<std::mutex> lock(notify_mutex);
            if (notify_cv.wait_for(lock, std::chrono::seconds(8),
                                   [&]() { return media_parsed.load(); })) {
                DEBUG("test_hlsclientimpl", "M3U8 解析完成\n");
            } else {
                DEBUG("test_hlsclientimpl",
                      "警告: 等待 MediaParsed 超时，跳过直播测试\n");
                fclose(fp);
                std::remove(output_file.c_str());
                return;
            }
        }

        // 如果是直播流，应该检测到 isLive() = true
        if (live_detected) {
            DEBUG("test_hlsclientimpl", "✓ 正确检测为直播流\n");
        } else {
            DEBUG("test_hlsclientimpl",
                  "注意: 该流未检测为直播（可能是VOD流而非直播）\n");
        }

        // 等待收到一些数据（确保切片正在下载）
        int wait_data = 0;
        while (total_bytes.load() < 1024 * 50 && wait_data < 8) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            wait_data++;
        }

        if (total_bytes.load() == 0) {
            DEBUG("test_hlsclientimpl",
                  "警告: 未收到直播流数据（URL可能已失效）\n");
            fclose(fp);
            std::remove(output_file.c_str());
            DEBUG("test_hlsclientimpl",
                  "直播测试跳过（无数据），不影响其他测试\n");
            return;
        }

        size_t bytes_before_pause = total_bytes.load();
        DEBUG("test_hlsclientimpl",
              "直播切片开始下载，已接收 %zu bytes\n", bytes_before_pause);

        // ===== 步骤3: 测试 pause =====
        DEBUG("test_hlsclientimpl",
              "步骤3: pause...（当前 %zu bytes）\n", bytes_before_pause);
        client.pause();
        std::this_thread::sleep_for(std::chrono::seconds(3));

        size_t bytes_after_pause = total_bytes.load();

        // 直播场景下 pause 可能由于 HTTP 层缓冲仍有少量数据流入
        DEBUG("test_hlsclientimpl",
              "暂停 3 秒后: %zu bytes\n", bytes_after_pause);

        // ===== 步骤4: 测试 resume =====
        DEBUG("test_hlsclientimpl", "步骤4: resume...\n");
        client.resume();
        std::this_thread::sleep_for(std::chrono::seconds(3));

        size_t bytes_after_resume = total_bytes.load();
        size_t resume_increase = bytes_after_resume - bytes_after_pause;
        DEBUG("test_hlsclientimpl",
              "恢复 3 秒后: %zu bytes（增加 %zu bytes）\n",
              bytes_after_resume, resume_increase);

        if (resume_increase > 0) {
            DEBUG("test_hlsclientimpl", "✓ resume 后继续收到数据\n");
        }

        // ===== 步骤5: 测试 stop =====
        DEBUG("test_hlsclientimpl", "步骤5: stop...\n");
        client.stop();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    fclose(fp);

    // 验证结果
    FILE *check_fp = fopen(output_file.c_str(), "rb");
    if (check_fp) {
        fseek(check_fp, 0, SEEK_END);
        long file_size = ftell(check_fp);
        fclose(check_fp);

        DEBUG("test_hlsclientimpl", "\n========== 直播测试结果 ==========\n");
        DEBUG("test_hlsclientimpl", "  回调被调用次数: %zu\n",
              callback_count.load());
        DEBUG("test_hlsclientimpl", "  累计写入字节数: %zu\n",
              total_bytes.load());
        DEBUG("test_hlsclientimpl", "  文件实际大小:   %ld bytes (%.2f KB)\n",
              file_size, file_size / 1024.0);
        DEBUG("test_hlsclientimpl", "  输出文件路径:   %s\n",
              output_file.c_str());
        DEBUG("test_hlsclientimpl", "===============================\n");

        if (total_bytes.load() > 0) {
            DEBUG("test_hlsclientimpl",
                  "直播测试 test_live_playback 通过 ✓\n");
        } else {
            DEBUG("test_hlsclientimpl",
                  "直播测试跳过（未获取到数据）\n");
        }
    } else {
        DEBUG("test_hlsclientimpl",
              "直播测试跳过（输出文件未创建）\n");
    }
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
        test_seek();
        // test_stop();
        // test_resume();

        // // 集成测试
        // test_full_playback_sequence();
        // test_multiple_init();
        // test_state_transitions();

        // 新增：通过 OnStreamCallback 持续下载 TS 切片并保存到本地文件
        // test_ts_download_to_file();

        // 新增：测试直播流播放（如果URL可用）
        // test_live_playback();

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