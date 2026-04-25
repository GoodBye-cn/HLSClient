#ifndef HLS_CLIENT_IMPL_H_
#define HLS_CLIENT_IMPL_H_

#include "Http/HttpClient.h"
#include "Parser/M3U8Parser.h"
#include "Task/TaskQueue.h"

#include "HLSClient.h"

#include <atomic>
#include <cstddef>
#include <list>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

/**
 * @class HLSClientImpl
 * @brief HLS 客户端实现类，负责管理 HLS 流媒体的播放、暂停、seek、停止等操作。
 *
 * 该类使用事件驱动架构，包含一个主事件循环线程和一个工作线程。
 * 主线程处理外部命令（如
 * play、pause、stop）产生的事件，工作线程处理下载和解析任务。
 * 通过任务队列和事件队列进行线程间通信。
 */
class HLSClientImpl {

public:
  using OnStreamCallback = std::function<size_t(const char *data, size_t size)>;
  using OnMessageCallback =
      std::function<void(const HLSMessageType type, const std::string &msg)>;

private:
  /**
   * @enum EventType
   * @brief 事件类型枚举，表示客户端内部处理的各种事件
   */
  enum class EventType {
    Init,            ///< 初始化事件
    Play,            ///< 播放事件
    Pause,           ///< 暂停事件
    Seek,            ///< 跳转事件
    Stop,            ///< 停止事件
    Resume,          ///< 恢复播放事件
    Error,           ///< 一般错误事件
    PlayComplete,    ///< 播放完成事件
    MasterParsed,    ///< Master Playlist 解析完成事件
    MediaParsed,     ///< M3U8 文件解析完成事件
    SliceDownloaded, ///< 分片下载完成事件
    NetworkError,    ///< 网络错误事件
    SeekComplete     ///< 跳转完成事件
  };

  /**
   * @struct Event
   * @brief 事件数据结构，包含事件类型、时间戳和可选消息
   */
  struct Event {
    EventType type;  ///< 事件类型
    int time;        ///< 时间戳（单位可能为毫秒）
    std::string msg; ///< 可选的消息字符串
  };

  /**
   * @enum State
   * @brief 客户端状态枚举，表示客户端的当前状态
   */
  enum class State {
    Idle,    ///< 空闲状态，未初始化
    Parsing, ///< 解析状态，M3U8 正在解析中
    Ready,   ///< 准备就绪状态，M3U8 已解析完成
    Playing, ///< 播放状态
    Paused,  ///< 暂停状态
    Seeking, ///< 跳转状态
    Stopped, ///< 停止状态
    Ended,   ///< 播放结束状态
    Error    ///< 错误状态
  };

  /**
   * @enum TaskType
   * @brief 任务类型枚举，用于区分工作线程中的不同任务
   */
  enum class TaskType { DownloadM3U8, DownloadSlice, SeekSlice };

  /**
   * @brief
   * 消息类型枚举，用于区分不同类型的事件消息，向上回调的消息使用int和string
   */

public:
  /**
   * @brief 默认构造函数
   * @details 初始化成员变量，启动主事件循环线程
   */
  HLSClientImpl();

  /**
   * @brief 析构函数
   * @details 停止所有线程并清理资源
   */
  ~HLSClientImpl();

  /**
   * @brief 初始化 HLS 客户端
   * @param url M3U8 文件的 URL 地址
   * @details 启动工作线程，清空队列，发送初始化事件
   */
  void init(const std::string &url);

  /**
   * @brief 开始播放
   * @details 发送播放事件，如果当前状态为 Ready，则切换到 Playing
   * 状态并开始下载分片
   */
  void play();

  /**
   * @brief 暂停播放
   * @details 发送暂停事件，如果当前状态为 Playing，则暂停 HTTP 客户端并切换到
   * Paused 状态
   */
  void pause();

  /**
   * @brief 跳转到指定时间点
   * @param offset 跳转的时间偏移量（单位：毫秒）
   * @details 保存跳转时间，发送跳转事件，如果当前状态为 Playing，则停止 HTTP
   * 客户端并切换到 Seeking 状态
   */
  void seek(int offset);

  /**
   * @brief 停止播放
   * @details 发送停止事件，清空事件队列和任务队列，设置状态为 Stopped
   * @note 该方法会设置 m_running = false，触发主线程和工作线程退出
   */
  void stop();

  /**
   * @brief 恢复播放
   * @details 发送恢复事件，如果当前状态为 Paused，则恢复 HTTP 客户端并切换到
   * Playing 状态
   */
  void resume();

  /**
   * @brief 设置流回调函数
   * @param callback 流回调函数
   */
  void setStreamCallback(const OnStreamCallback &callback);

  /**
   * @brief 设置消息回调函数
   * @param callback 消息回调函数
   */
  void setMessageCallback(const OnMessageCallback &callback);

private:
  /**
   * @brief 检查主线程是否正在运行
   * @return true 主线程正在运行，false 主线程已停止
   */
  bool isRunning() const;

  /**
   * @brief 检查工作线程是否正在运行
   * @return true 工作线程正在运行，false 工作线程已停止
   */
  bool workerLooping() const;

  /**
   * @brief 主事件循环线程函数
   * @details 不断从事件队列中取出事件并处理，直到 isRunning() 返回 false
   */
  void run();

  /**
   * @brief 工作线程函数
   * @details 不断从任务队列中取出任务并执行，直到 workerLooping() 返回 false
   */
  void workerProc();

  /**
   * @brief 停止工作线程
   * @details 设置工作线程运行标志为 false，停止 HTTP
   * 客户端，清空任务队列，等待工作线程结束
   */
  void stopWorker();

  /**
   * @brief 处理事件
   * @param event 待处理的事件
   * @details 根据事件类型执行相应的操作，包括状态转换和任务提交
   */
  void handleEvent(const Event &event);

  /**
   * @brief 下载分片任务
   * @details 下载分片操作，完成后发送 SliceDownloaded 事件
   */
  void downloadSlice();

  /**
   * @brief 下载 M3U8 文件任务
   * @details 下载 M3U8 文件操作，完成后发送 M3U8Downloaded 事件
   */
  void downloadM3U8();

  /**
   * @brief 解析 M3U8 文件任务
   * @details 解析 M3U8 文件操作，完成后发送 M3U8Parsed 事件并切换到 Ready 状态
   */
  void parseM3U8();

  /**
   * @brief 跳转分片任务
   * @details 跳转操作，完成后发送 SeekComplete 事件
   */
  void seekSlice();

  /**
   * @brief 设置客户端状态
   * @param state 新的状态
   */
  void setState(State state);

  /**
   * @brief 获取下一个分片URL
   * @return std::string 分片URL，如果已到结尾则返回空字符串
   */
  std::string getNextSegmentUrl();

  /**
   * @brief 根据时间跳转到指定分片
   * @param time 时间（毫秒）
   * @return int 分片索引，-1表示失败
   */
  int seekToTime(int time);

  /**
   * @brief 加载并解析M3U8文件
   * @param url M3U8文件URL
   * @param content M3U8文件内容
   * @return bool 是否成功
   */
  bool parseM3U8(const std::string &url, const std::string &content);

  /**
   * @brief 从URL提取基础URL（最后一个/之前的部分）
   * @param url 完整URL
   * @return std::string 基础URL
   */
  static std::string extractBaseUrl(const std::string &url);

public:
  /**
   * @brief 是否是直播流
   */
  bool isLive() const { return m_isLive; }

  /**
   * @brief 获取直播目标时长
   */
  int getLiveTargetDuration() const { return m_liveTargetDuration; }

  size_t onDataCallback(char *data, size_t len);

  /**
   * @brief 重新加载直播流的 Media Playlist，发现新的切片
   * @return true如果发现了新的切片
   */
  bool reloadLivePlaylist();

private:
  HttpClient m_httpClient; ///< HTTP 客户端，用于下载 M3U8 和分片
  TaskQueue m_taskQueue; ///< 任务队列，工作线程从中获取任务执行
  std::list<Event> m_eventQueue; ///< 事件队列，主线程从中获取事件处理
  std::thread m_thread;          ///< 主事件循环线程
  std::thread m_workerThread; ///< 工作线程，处理下载和解析任务
  std::atomic_bool m_running; ///< 主线程运行标志，true 表示主线程正在运行
  std::atomic_bool
      m_workerRunning; ///< 工作线程运行标志，true 表示工作线程正在运行
  std::atomic_bool m_isSeeking; ///< seek 进行中标志，防止下载失败误报 NetworkError
  std::mutex m_mutex; ///< 保护事件队列的互斥锁

  State m_state; ///< 当前客户端状态

  int m_seekTime; ///< 跳转的目标时间（单位：毫秒）

  OnStreamCallback m_streamCallback;   ///< 流数据回调函数
  OnMessageCallback m_messageCallback; ///< 消息回调函数

  // M3U8解析相关成员
  std::string m_m3u8Url;                  ///< M3U8文件URL
  M3U8Parser m_parser;                    ///< M3U8解析器
  M3U8Parser::ParseResult m_parseResult;  ///< 解析结果
  size_t m_currentSegmentIndex;           ///< 当前分片索引
  std::vector<std::string> m_segmentUrls; ///< 分片URL列表
  double m_totalDuration;                 ///< 总时长（秒）

  // Live streaming 相关成员
  bool m_isLive;                   ///< 是否为直播流
  int m_liveTargetDuration;        ///< 直播目标时长（秒）
  std::set<std::string> m_downloadedSegmentUrls; ///< 已下载的切片URL集合（用于直播滑动窗口）

  const static char *TAG; ///< 日志标签
};

#endif