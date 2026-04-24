/**
 * @file test_m3u8_parser.cc
 * @brief M3U8解析器测试程序 - 专注于远程URL测试
 * 
 * 测试HLSClientImpl的downloadM3U8和parseM3U8方法（通过间接方式）
 * 使用远程M3U8地址：https://test-streams.mux.dev/x36xhzz/x36xhzz.m3u8
 */

#include "Parser/M3U8Parser.h"
#include "HLSClientImpl.h"
#include "Http/HttpClient.h"
#include <Log/Log.h>

#include <iostream>
#include <iomanip>
#include <thread>
#include <chrono>
#include <string>
#include <cassert>

using namespace std;

// 测试URL
const string TEST_M3U8_URL = "https://test-streams.mux.dev/x36xhzz/x36xhzz.m3u8";
// const string TEST_M3U8_URL = "http://devimages.apple.com/iphone/samples/bipbop/gear1/prog_index.m3u8";

/**
 * @brief 测试HttpClient下载M3U8文件
 * 
 * 直接测试下载功能，模拟downloadM3U8方法的核心逻辑
 */
bool testHttpClientDownload() {
    cout << "=========================================" << endl;
    cout << "测试HttpClient下载M3U8文件" << endl;
    cout << "URL: " << TEST_M3U8_URL << endl;
    cout << "=========================================" << endl;
    
    HttpClient httpClient;
    HttpClient::Response response;
    
    cout << "正在下载M3U8文件..." << endl;
    bool downloadResult = httpClient.get(TEST_M3U8_URL, response);
    
    if (!downloadResult) {
        cout << "ERROR: HttpClient下载失败" << endl;
        return false;
    }
    
    cout << "HTTP状态码: " << response.code << endl;
    cout << "下载大小: " << response.body.size() << " 字节" << endl;
    
    if (response.code != 200) {
        cout << "ERROR: HTTP状态码不是200" << endl;
        return false;
    }
    
    if (response.body.empty()) {
        cout << "ERROR: 下载内容为空" << endl;
        return false;
    }
    
    cout << "下载测试通过" << endl;
    return true;
}

/**
 * @brief 测试M3U8Parser解析功能
 * 
 * 下载M3U8内容后使用M3U8Parser解析，模拟parseM3U8方法的核心逻辑
 */
bool testM3U8ParserParse() {
    cout << endl << "=========================================" << endl;
    cout << "测试M3U8Parser解析功能" << endl;
    cout << "=========================================" << endl;
    
    // 首先下载内容
    HttpClient httpClient;
    HttpClient::Response response;
    
    if (!httpClient.get(TEST_M3U8_URL, response)) {
        cout << "ERROR: 下载失败，无法进行解析测试" << endl;
        return false;
    }
    
    if (response.code != 200 || response.body.empty()) {
        cout << "ERROR: 下载内容无效" << endl;
        return false;
    }
    
    cout << "下载内容大小: " << response.body.size() << " 字节" << endl;
    
    // 提取基础URL
    string baseUrl = TEST_M3U8_URL;
    size_t lastSlash = baseUrl.find_last_of('/');
    if (lastSlash != string::npos) {
        baseUrl = baseUrl.substr(0, lastSlash + 1);
    }
    
    cout << "基础URL: " << baseUrl << endl;
    
    // 解析M3U8内容
    M3U8Parser parser;
    auto parseResult = parser.parse(response.body, baseUrl);
    
    if (parseResult.type == M3U8Parser::Type::UNKNOWN) {
        cout << "ERROR: 解析失败: " << parser.getLastError() << endl;
        return false;
    }
    
    cout << "解析成功!" << endl;
    cout << "M3U8类型: " << (parseResult.type == M3U8Parser::Type::MASTER ? "Master Playlist" : "Media Playlist") << endl;
    
    if (parseResult.type == M3U8Parser::Type::MASTER) {
        cout << "流数量: " << parseResult.streams.size() << endl;
        if (!parseResult.streams.empty()) {
            cout << "第一个流信息:" << endl;
            cout << "  Bandwidth: " << parseResult.streams[0].bandwidth << " bps" << endl;
            cout << "  Resolution: " << parseResult.streams[0].resolution << endl;
            cout << "  Codecs: " << parseResult.streams[0].codecs << endl;
            cout << "  URL: " << parseResult.streams[0].url << endl;
        }
    } else {
        cout << "分片数量: " << parseResult.mediaPlaylist.segments.size() << endl;
        double totalDuration = 0.0;
        for (const auto& segment : parseResult.mediaPlaylist.segments) {
            totalDuration += segment.duration;
        }
        cout << "总时长: " << fixed << setprecision(2) << totalDuration << "s" << endl;
        
        if (!parseResult.mediaPlaylist.segments.empty()) {
            cout << "第一个分片信息:" << endl;
            cout << "  时长: " << parseResult.mediaPlaylist.segments[0].duration << "s" << endl;
            cout << "  URL: " << parseResult.mediaPlaylist.segments[0].url << endl;
        }
    }
    
    // 测试URL合并功能
    cout << endl << "测试URL合并功能..." << endl;
    string testBaseUrl = "https://example.com/path/to/";
    string testRelativeUrl = "segment1.ts";
    string combinedUrl = M3U8Parser::CombineUrl(testBaseUrl, testRelativeUrl);
    
    if (combinedUrl == "https://example.com/path/to/segment1.ts") {
        cout << "URL合并测试通过: " << combinedUrl << endl;
    } else {
        cout << "ERROR: URL合并测试失败: " << combinedUrl << endl;
        return false;
    }
    
    cout << "解析测试通过" << endl;
    return true;
}

/**
 * @brief 测试HLSClientImpl初始化流程
 * 
 * 通过init方法间接测试downloadM3U8和parseM3U8方法
 * init方法会触发下载和解析任务
 */
bool testHLSClientImplInit() {
    cout << endl << "=========================================" << endl;
    cout << "测试HLSClientImpl初始化流程" << endl;
    cout << "=========================================" << endl;
    
    cout << "创建HLSClientImpl实例..." << endl;
    HLSClientImpl client;
    
    // 给构造函数时间启动线程
    this_thread::sleep_for(chrono::milliseconds(100));
    
    cout << "调用init方法..." << endl;
    client.init(TEST_M3U8_URL);
    
    cout << "等待异步下载和解析..." << endl;
    // 等待足够时间让下载和解析发生
    this_thread::sleep_for(chrono::milliseconds(3000));
    
    cout << "测试基本操作..." << endl;
    // 测试其他公共方法确保不会崩溃
    client.play();
    this_thread::sleep_for(chrono::milliseconds(500));
    
    client.pause();
    this_thread::sleep_for(chrono::milliseconds(500));
    
    client.resume();
    this_thread::sleep_for(chrono::milliseconds(10000));
    
    client.seek(5000); // 跳转到5秒位置
    this_thread::sleep_for(chrono::milliseconds(500));
    
    cout << "停止客户端..." << endl;
    client.stop();
    
    // 给停止操作时间
    this_thread::sleep_for(chrono::milliseconds(500));
    
    cout << "HLSClientImpl初始化测试完成" << endl;
    cout << "注意: 此测试主要验证流程不会崩溃，实际下载和解析在后台线程中进行" << endl;
    
    return true;
}

/**
 * @brief 测试完整的HLS工作流程
 * 
 * 集成测试，模拟完整的HLS客户端使用场景
 */
bool testFullHLSWorkflow() {
    cout << endl << "=========================================" << endl;
    cout << "测试完整HLS工作流程" << endl;
    cout << "=========================================" << endl;
    
    cout << "步骤1: 创建HLSClientImpl实例" << endl;
    HLSClientImpl client;
    this_thread::sleep_for(chrono::milliseconds(100));
    
    cout << "步骤2: 初始化客户端" << endl;
    client.init(TEST_M3U8_URL);
    this_thread::sleep_for(chrono::milliseconds(2000));
    
    cout << "步骤3: 开始播放" << endl;
    client.play();
    this_thread::sleep_for(chrono::milliseconds(1000));
    
    cout << "步骤4: 暂停播放" << endl;
    client.pause();
    this_thread::sleep_for(chrono::milliseconds(500));
    
    cout << "步骤5: 恢复播放" << endl;
    client.resume();
    this_thread::sleep_for(chrono::milliseconds(500));
    
    cout << "步骤6: 跳转到不同位置" << endl;
    client.seek(10000); // 10秒
    this_thread::sleep_for(chrono::milliseconds(10000));
    
    client.seek(20000); // 20秒
    this_thread::sleep_for(chrono::milliseconds(10000));
    
    cout << "步骤7: 停止播放" << endl;
    client.stop();
    this_thread::sleep_for(chrono::milliseconds(500));
    
    cout << "完整工作流程测试完成" << endl;
    return true;
}

/**
 * @brief 主测试函数
 */
int main() {
    cout << "=========================================" << endl;
    cout << "M3U8解析器远程URL测试程序" << endl;
    cout << "测试URL: " << TEST_M3U8_URL << endl;
    cout << "=========================================" << endl << endl;
    
    // 设置日志级别
    setLogLevel(LOG_LEVEL_DEBUG);
    
    bool allTestsPassed = true;
    
    try {
        // 测试1: HttpClient下载功能
        if (!testHttpClientDownload()) {
            cout << "ERROR: HttpClient下载测试失败" << endl;
            allTestsPassed = false;
        }
        
        // 测试2: M3U8Parser解析功能
        if (!testM3U8ParserParse()) {
            cout << "ERROR: M3U8Parser解析测试失败" << endl;
            allTestsPassed = false;
        }
        
        // 测试3: HLSClientImpl初始化流程
        if (!testHLSClientImplInit()) {
            cout << "ERROR: HLSClientImpl初始化测试失败" << endl;
            allTestsPassed = false;
        }
        
        // 测试4: 完整HLS工作流程
        if (!testFullHLSWorkflow()) {
            cout << "ERROR: 完整HLS工作流程测试失败" << endl;
            allTestsPassed = false;
        }
        
    } catch (const exception& e) {
        cout << "异常发生: " << e.what() << endl;
        allTestsPassed = false;
    } catch (...) {
        cout << "未知异常发生" << endl;
        allTestsPassed = false;
    }
    
    cout << endl << "=========================================" << endl;
    if (allTestsPassed) {
        cout << "所有测试通过!" << endl;
        cout << "=========================================" << endl;
        return 0;
    } else {
        cout << "部分测试失败!" << endl;
        cout << "=========================================" << endl;
        return 1;
    }
}