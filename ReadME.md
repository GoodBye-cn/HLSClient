# HLS 流媒体客户端

## 项目概述

HLS（HTTP Live Streaming）流媒体客户端是一个 C++ 实现的高性能 HLS 播放器库。该项目采用事件驱动架构和状态机设计，支持 HLS 流的播放、暂停、跳转、恢复等基本操作。

### 主要特性

- **多线程架构**：主线程处理状态机事件，工作线程处理网络下载和解析任务
- **完整状态机**：支持 HLS 播放的所有状态（初始化、就绪、播放、暂停、跳转、结束、停止、错误）
- **事件驱动**：通过事件队列实现线程间通信，保证线程安全
- **依赖清晰**：基于 libcurl、OpenSSL 和日志库实现网络和加密功能
- **易于集成**：提供简洁的 API 接口，易于集成到现有项目中

## 项目结构

```
HLS/
├── CMakeLists.txt          # CMake 构建配置
├── Hls.cc                  # 示例主程序
├── ReadME.md               # 项目文档
├── Include/
│   └── HLSClient.h         # 公共 API 头文件
├── Src/
│   ├── HLSClientImpl.h     # HLS 客户端实现类头文件
│   ├── HLSClientImpl.cc    # HLS 客户端实现类源文件
│   ├── Http/               # HTTP 客户端模块
│   └── Task/               # 任务队列模块
├── Depends/
│   ├── Include/            # 第三方库头文件
│   └── Libs/               # 预编译的第三方库
├── tests/                  # 测试文件
└── build/                  # 构建输出目录
```

## 构建说明

### 前置依赖

- **CMake** 3.10 或更高版本
- **C++17** 兼容编译器（推荐 clang++）
- **第三方库**：项目已包含预编译的依赖库
  - libcurl：HTTP 客户端库
  - OpenSSL：加密支持
  - 日志库：日志输出

### 构建步骤

1. **创建构建目录**
   ```bash
   mkdir build && cd build
   ```

2. **配置 CMake**
   ```bash
   cmake ..
   ```

3. **编译项目**
   ```bash
   cmake --build . --parallel
   ```

4. **运行示例程序**
   ```bash
   ./hls
   ```

### 构建选项

- **指定编译器**：默认使用 clang++，可通过 CMake 变量覆盖
  ```bash
  cmake -DCMAKE_CXX_COMPILER=g++ ..
  ```

- **构建类型**：默认使用 Debug 模式，可修改 CMakeLists.txt 中的 `CMAKE_BUILD_TYPE`

## API 使用示例

### 基本使用

```cpp
#include "HLSClient.h"

int main() {
    HLSClient client;
    
    // 1. 初始化 HLS 客户端
    client.init("http://example.com/stream.m3u8");
    
    // 2. 开始播放
    client.play();
    
    // 3. 暂停播放
    client.pause();
    
    // 4. 恢复播放
    client.resume();
    
    // 5. 跳转到指定时间点（毫秒）
    client.seek(30000);  // 跳转到 30 秒
    
    // 6. 停止播放
    client.stop();
    
    return 0;
}
```

### 完整示例

参考项目根目录的 `Hls.cc` 文件，该文件演示了基本的程序结构和日志配置。

## 状态机设计

### 状态机状态

| 状态 | 描述 |
|------|------|
| **初始状态 (Init)** | HLS 客户端库的初始化状态。状态机主线程已启动，工作线程尚未启动。调用 `init()` 接口后，设置播放参数并启动工作线程。 |
| **就绪状态 (Ready)** | 工作线程已就绪。 |
| **播放状态 (Playing)** | M3U8 文件已下载并解析完成，切片信息已准备好，开始下载切片数据并通过回调将数据发送到上层应用。 |
| **暂停状态 (Paused)** | 停止向上层回调数据，暂停下载切片数据。可通过 `resume()` 恢复播放。 |
| **跳转状态 (Seeking)** | 取消正在下载的切片，停止回调数据。获取指定时间点的切片信息后，直接进入播放状态。 |
| **结束状态 (Ended)** | 最后一个切片下载完成。工作线程不停止，仍可接受 seek 事件和重新播放事件。等待调用 `stop()`。 |
| **停止状态 (Stopped)** | 停止回调数据，取消正在下载的切片。本次播放结束，停止工作线程。工作线程结束后回到初始状态，清空本次播放遗留的数据。 |
| **错误状态 (Error)** | 包括网络错误、解析错误等。直接停止播放，停止工作线程，回调错误信息。可通过 `init()` 重新初始化。 |

### 状态转换图

```
[Init] --init()--> [Ready] --play()--> [Playing]
    ^                                       |
    |                                       |--pause()--> [Paused]
    |                                       |--seek()--> [Seeking]
    |                                       |--stop()--> [Stopped]
    |                                       |--error()--> [Error]
    |                                       |--playback_complete()--> [Ended]
    |                                       |
[Stopped] <--stop()-- [Ended]              |
    |                                       |
    +---------------------------------------+
```

### 状态转换表

| 当前状态 | 事件/操作 | 下一状态 | 说明 |
|----------|-----------|----------|------|
| Init | init() | Ready | 初始化 HLS 客户端 |
| Ready | play() | Playing | 开始播放 |
| Playing | pause() | Paused | 暂停播放 |
| Paused | resume() | Playing | 恢复播放 |
| Playing | seek() | Seeking | 跳转到指定时间 |
| Seeking | seek_complete() | Playing | 跳转完成，恢复播放 |
| Playing | playback_complete() | Ended | 播放完成 |
| Ended | stop() | Stopped | 停止播放 |
| Stopped | init() | Init | 重新初始化 |
| Playing | stop() | Stopped | 停止播放 |
| Playing | network_error() | Error | 网络错误 |
| Playing | m3u8_parse_error() | Error | M3U8 解析错误 |
| Playing | slice_download_error() | Error | 切片下载错误 |

### 事件类型

HLS 客户端内部使用事件驱动机制，支持以下事件类型：

| 事件 | 描述 |
|------|------|
| **Play** | 开始播放事件 |
| **Pause** | 暂停播放事件 |
| **Resume** | 继续播放事件 |
| **Seek** | 拖动/跳转事件 |
| **Replay** | 重新播放事件 |
| **Stop** | 停止播放事件 |
| **PlaybackComplete** | 播放完成事件 |
| **M3U8DownloadComplete** | M3U8 文件下载完成事件 |
| **M3U8ParseError** | M3U8 解析错误事件 |
| **NetworkError** | 网络请求错误事件 |
| **SliceDownloadComplete** | 切片下载完成事件 |
| **SeekComplete** | Seek 操作完成事件 |

## 线程架构

### 主线程（状态机线程）
- **职责**：处理状态机事件，管理状态转换
- **特点**：
  - 运行主事件循环，监听事件队列
  - 根据当前状态处理不同类型的事件
  - 负责任务的调度和状态同步
  - 保证线程安全的状态转换

### 工作线程（下载/解析线程）
- **职责**：下载 M3U8 文件和切片数据，解析 M3U8，回调数据到上层
- **任务类型**：
  1. **下载并解析 M3U8 文件**
  2. **下载切片数据**，并通过回调将数据发送到上层应用
  3. **停止工作线程**（清理资源）

### 线程间通信
- **事件队列**：主线程向工作线程发送事件
- **任务队列**：工作线程从任务队列获取任务执行
- **互斥锁**：保护共享资源（如状态、队列）的线程安全

### 工作线程伪代码

```cpp
void workerThreadProc() {
    while (isRunning) {
        Task::SharedPtr task = getTask();
        if (task == nullptr) {
            break;
        }
        processTask(task);
    }
}
```

## 类设计

### HLSClientImpl 类

HLS 客户端的核心实现类，采用事件驱动架构：

```cpp
class HLSClientImpl {
private:
    enum class EventType { Init, Play, Pause, Seek, Stop, Resume, Error, ... };
    enum class State { Idle, Ready, Playing, Paused, Seeking, Stopped, Ended, Error };
    enum class TaskType { DownloadM3U8, DownloadSlice, ParseM3U8, SeekSlice };
    
public:
    HLSClientImpl();           // 构造函数
    ~HLSClientImpl();          // 析构函数
    
    void init(const std::string &url);  // 初始化
    void play();               // 开始播放
    void pause();              // 暂停播放
    void seek(int offset);     // 跳转（毫秒）
    void stop();               // 停止播放
    void resume();             // 恢复播放
    
private:
    void run();                // 主事件循环
    void workerProc();         // 工作线程函数
    void handleEvent(const Event &event); // 事件处理
    // ... 其他私有方法
};
```

### 关键组件

1. **HttpClient**：HTTP 客户端，负责网络请求
2. **TaskQueue**：任务队列，管理待执行任务
3. **事件队列**：线程间通信的事件管道
4. **状态机**：管理播放状态和状态转换

## 错误处理

### 错误类型
1. **网络错误**：HTTP 请求失败、连接超时等
2. **解析错误**：M3U8 文件格式错误、切片信息解析失败
3. **状态错误**：非法状态转换、无效操作
4. **资源错误**：内存分配失败、线程创建失败

### 错误恢复策略
1. **自动重试**：网络错误可配置重试次数
2. **状态回退**：错误发生时回退到安全状态
3. **错误回调**：通过回调函数通知上层应用
4. **资源清理**：确保错误状态下资源正确释放

## 性能优化

### 缓冲区管理
- **预下载**：提前下载后续切片，减少播放卡顿
- **缓存策略**：LRU 缓存已下载的切片数据
- **内存复用**：复用下载缓冲区，减少内存分配

### 网络优化
- **连接复用**：复用 HTTP 连接，减少握手开销
- **并行下载**：支持多个切片并行下载
- **带宽适应**：根据网络状况调整下载策略

## 测试

### 单元测试
项目包含测试框架，可运行测试程序验证功能：

```bash
cd build
./test_http
```

### 测试覆盖
1. **状态转换测试**：验证状态机正确性
2. **网络测试**：模拟各种网络场景
3. **错误测试**：验证错误处理机制
4. **性能测试**：评估内存和 CPU 使用情况

## 贡献指南

1. **代码风格**：遵循项目现有的代码风格
2. **提交信息**：使用清晰的提交信息
3. **测试**：新功能需包含相应测试
4. **文档**：更新相关文档说明

## 许可证

本项目采用 MIT 许可证。详情请参阅项目根目录的 LICENSE 文件（如果存在）。

## 故障排除

### 常见问题

1. **编译错误**：确保安装了正确的依赖库和编译器版本
2. **运行时错误**：检查网络连接和 M3U8 URL 的有效性
3. **内存泄漏**：使用内存检测工具（如 Valgrind）检查
4. **线程问题**：使用线程检查工具诊断死锁和竞态条件

### 调试技巧
- 启用详细日志：设置日志级别为 `LOG_LEVEL_DEBUG`
- 检查状态转换：添加状态转换跟踪日志
- 网络调试：使用 Wireshark 或 tcpdump 监控网络流量

## 未来规划

1. **HLS 扩展支持**：支持加密流、字幕、多语言等
2. **协议扩展**：支持 DASH 等其他流媒体协议
3. **平台适配**：增加 Windows、macOS 等平台支持
4. **性能优化**：进一步优化内存使用和网络性能

---

*文档最后更新：2025年4月*
*如有问题或建议，请提交 Issue 或 Pull Request。*