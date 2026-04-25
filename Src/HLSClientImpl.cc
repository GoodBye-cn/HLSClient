/**
 * @file HLSClientImpl.cc
 * @brief HLSClientImpl 类的实现文件
 *
 * 该文件包含了 HLSClientImpl 类的所有方法实现，包括：
 * - 构造函数和析构函数
 * - 公共接口方法（init, play, pause, seek, stop, resume）
 * - 私有辅助方法和线程函数
 */

#include "HLSClientImpl.h"

#include <Log/Log.h>

#include <cstddef>
#include <functional>
#include <mutex>
#include <thread>

const char *HLSClientImpl::TAG = "HLSClientImpl";

HLSClientImpl::HLSClientImpl() {
  m_workerRunning = false;
  m_running = true;
  m_state = State::Idle;
  m_seekTime = 0;
  m_currentSegmentIndex = 0;
  m_totalDuration = 0.0;
  m_isLive = false;
  m_liveTargetDuration = 0;
  m_isSeeking = false;
  m_streamCallback = nullptr;
  m_messageCallback = nullptr;
  m_thread = std::thread(&HLSClientImpl::run, this);
}

HLSClientImpl::~HLSClientImpl() {

  // 如果工作线程正在运行，则停止工作线程，如果不加判断可能导致双线程竞争，join阻塞
  if (workerLooping()) {
    stopWorker();
  }

  if (isRunning()) {
    m_running = false;
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_eventQueue.clear();
    }
    DEBUG(TAG, "Destructor called\n");
    if (m_thread.joinable()) {
      m_thread.join();
    }
  }
}

void HLSClientImpl::init(const std::string &url) {
  // 保存M3U8 URL
  m_m3u8Url = url;

  // 创建并发送初始化事件
  Event event;
  event.type = EventType::Init;
  std::lock_guard<std::mutex> lock(m_mutex);
  m_eventQueue.push_back(event);
}

void HLSClientImpl::play() {
  // 创建并发送播放事件
  Event event;
  event.type = EventType::Play;
  std::lock_guard<std::mutex> lock(m_mutex);
  m_eventQueue.push_back(event);
}

void HLSClientImpl::pause() {
  // 创建并发送暂停事件
  Event event;
  event.type = EventType::Pause;
  std::lock_guard<std::mutex> lock(m_mutex);
  m_eventQueue.push_back(event);
}

void HLSClientImpl::resume() {
  // 创建并发送恢复事件
  Event event;
  event.type = EventType::Resume;
  std::lock_guard<std::mutex> lock(m_mutex);
  m_eventQueue.push_back(event);
}

void HLSClientImpl::seek(int offet) {
  // 保存跳转时间并发送跳转事件
  m_seekTime = offet;
  Event event;
  event.type = EventType::Seek;
  std::lock_guard<std::mutex> lock(m_mutex);
  m_eventQueue.push_back(event);
}

void HLSClientImpl::stop() {

  // 如果客户端已经停止，则直接返回
  if (!isRunning() && !workerLooping()) {
    DEBUG(TAG, "HLS client already stopped\n");
    return;
  }

  // 清空事件队列和任务队列，然后发送停止事件
  std::lock_guard<std::mutex> lock(m_mutex);
  m_eventQueue.clear();
  m_taskQueue.clear();

  Event event;
  event.type = EventType::Stop;
  m_eventQueue.push_back(event);
}

void HLSClientImpl::setStreamCallback(const OnStreamCallback &callback) {
  m_streamCallback = callback;
}

void HLSClientImpl::setMessageCallback(const OnMessageCallback &callback) {
  m_messageCallback = callback;
}

size_t HLSClientImpl::onDataCallback(char *data, size_t len) {
  if (m_streamCallback == nullptr) {
    return len;
  }
  if (m_state != State::Playing) {
    return 0;
  }
  return m_streamCallback(data, len);
}

bool HLSClientImpl::isRunning() const { return m_running; }

bool HLSClientImpl::workerLooping() const { return m_workerRunning; }

void HLSClientImpl::run() {
  // 主事件循环：不断检查事件队列并处理事件
  while (isRunning()) {
    std::unique_lock<std::mutex> lock(m_mutex);
    // 如果事件队列为空，则释放锁并短暂休眠，避免忙等待
    if (m_eventQueue.empty()) {
      lock.unlock();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      continue;
    }
    // 从队列中取出一个事件并处理
    Event event = m_eventQueue.front();
    m_eventQueue.pop_front();
    lock.unlock();
    handleEvent(event);
  }
  DEBUG(TAG, "run thread exited\n");
}

void HLSClientImpl::workerProc() {
  // 工作线程循环：不断检查任务队列并执行任务
  while (workerLooping()) {
    // 如果任务队列为空，则短暂休眠，避免忙等待
    if (m_taskQueue.empty()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      continue;
    }

    // 从任务队列中取出一个任务并执行
    auto task = m_taskQueue.pop();
    task->execute();
  }
  DEBUG(TAG, "worker thread exited\n");
}

void HLSClientImpl::stopWorker() {
  // 设置工作线程运行标志为 false，使其退出循环
  m_workerRunning = false;

  // 停止 HTTP 客户端并清空任务队列
  m_httpClient.stop();
  m_taskQueue.clear();
  // 等待工作线程结束
  if (m_workerThread.joinable()) {
    DEBUG(TAG, "Stopping worker thread\n");
    m_workerThread.join();
  }
}

void HLSClientImpl::downloadSlice() {
  // 循环下载所有剩余的分片
  while (workerLooping()) {
    // 获取下一个分片URL
    std::string segmentUrl = getNextSegmentUrl();

    if (segmentUrl.empty()) {
      // 所有当前已知的切片都已下载完成
      // 如果是直播流且未结束，则重新加载播放列表获取新切片
      if (m_isLive && !m_parseResult.mediaPlaylist.endList) {
        DEBUG(TAG, "Live stream: all known segments downloaded, "
                   "reloading playlist...\n");

        // 根据 TARGETDURATION 决定等待时间（最小1秒，最大30秒）
        int sleepMs = std::max(
            1000, std::min(30000, (m_liveTargetDuration > 0
                                       ? m_liveTargetDuration * 1000 / 2
                                       : 5000)));
        // 分段睡眠，每 100ms 检查一次停止信号，避免 stop()
        // 等待过久，因为sleep时，线程会阻塞stop()，导致stopWorker()一直等待
        for (int waited = 0; waited < sleepMs; waited += 100) {
          if (!workerLooping()) {
            DEBUG(TAG, "Worker stopped during live playlist wait\n");
            return;
          }
          std::this_thread::sleep_for(std::chrono::milliseconds(waited));
        }

        // 重新加载 Media Playlist
        if (reloadLivePlaylist()) {
          DEBUG(TAG, "New segments found in live playlist, continuing...\n");
          continue; // 继续下载新切片
        } else {
          DEBUG(TAG, "No new segments yet, will retry...\n");
          continue; // 继续循环重试
        }
      }

      // VOD 流或直播已结束，发送播放完成事件
      DEBUG(TAG, "%s: no more segments to download\n",
            m_isLive ? "Live stream ended" : "VOD complete");
      Event event;
      event.type = EventType::PlayComplete;
      std::lock_guard<std::mutex> lock(m_mutex);
      m_eventQueue.push_back(event);
      return;
    }

    DEBUG(TAG, "Downloading slice: %s\n", segmentUrl.c_str());

    // 使用带回调的HttpClient下载分片，数据通过onDataCallback直接向上层回调
    HttpClient::Response response;
    auto callback = std::bind(&HLSClientImpl::onDataCallback, this,
                              std::placeholders::_1, std::placeholders::_2);

    if (!m_httpClient.get(segmentUrl, callback, response)) {
      DEBUG(TAG, "Failed to download slice: %s\n", segmentUrl.c_str());

      // 如果 seek 正在进行中，下载被 seek 中断是预期行为，静默退出
      if (m_isSeeking) {
        DEBUG(TAG, "Download interrupted by seek, exiting gracefully\n");
        return;
      }

      // 直播场景下，单个切片失败不一定是致命的（可能是旧切片已从服务器删除）
      if (m_isLive) {
        DEBUG(TAG,
              "Live stream: segment download failed, will retry next cycle\n");
        continue;
      }

      // 发送网络错误事件
      Event event;
      event.type = EventType::NetworkError;
      event.msg = "Failed to download segment: " + segmentUrl;
      std::lock_guard<std::mutex> lock(m_mutex);
      m_eventQueue.push_back(event);
      return;
    }

    if (response.code != 200) {
      DEBUG(TAG, "Slice download failed with HTTP code: %d\n", response.code);

      // 如果 seek 正在进行中，下载被 seek 中断是预期行为，静默退出
      if (m_isSeeking) {
        DEBUG(TAG, "Download interrupted by seek, exiting gracefully\n");
        return;
      }

      // 直播场景下，404 可能是旧切片已过期，跳过即可
      if (m_isLive && response.code == 404) {
        DEBUG(TAG, "Live stream: segment 404 (expired), skipping\n");
        continue;
      }

      // 发送网络错误事件
      Event event;
      event.type = EventType::NetworkError;
      event.msg = "Segment download failed with HTTP code " +
                  std::to_string(response.code) + ": " + segmentUrl;
      std::lock_guard<std::mutex> lock(m_mutex);
      m_eventQueue.push_back(event);
      return;
    }

    DEBUG(TAG, "Slice downloaded successfully: %s\n", segmentUrl.c_str());

    // 记录已下载的切片URL（用于直播滑动窗口跟踪）
    m_downloadedSegmentUrls.insert(segmentUrl);

    // 下载完成后发送 SliceDownloaded 事件
    Event event;
    event.type = EventType::SliceDownloaded;
    event.msg = segmentUrl;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_eventQueue.push_back(event);

    // 检查是否需要暂停或停止
    if (!workerLooping()) {
      DEBUG(TAG, "Worker stopped, exiting download loop\n");
      return;
    }

    // 短暂休眠，避免忙等待
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
}

bool HLSClientImpl::reloadLivePlaylist() {
  DEBUG(TAG, "Reloading live playlist: %s\n", m_m3u8Url.c_str());

  // 下载最新的 Media Playlist
  HttpClient::Response response;
  if (!m_httpClient.get(m_m3u8Url, response)) {
    DEBUG(TAG, "Failed to reload live playlist\n");
    return false;
  }

  if (response.code != 200) {
    DEBUG(TAG, "Live playlist reload failed with HTTP code: %d\n",
          response.code);
    return false;
  }

  // 解析新的播放列表
  std::string baseUrl = extractBaseUrl(m_m3u8Url);
  M3U8Parser::ParseResult newResult = m_parser.parse(response.body, baseUrl);

  if (newResult.type != M3U8Parser::Type::MEDIA) {
    DEBUG(TAG, "Failed to parse reloaded live playlist\n");
    return false;
  }

  // 检查直播是否结束（新增了 ENDLIST 标记）
  bool streamEnded = newResult.mediaPlaylist.endList;
  if (!m_parseResult.mediaPlaylist.endList && streamEnded) {
    DEBUG(TAG, "Live stream has ended (ENDLIST found)\n");
    m_parseResult.mediaPlaylist.endList = true;
  }

  // 更新解析结果
  m_parseResult = newResult;
  m_liveTargetDuration = newResult.mediaPlaylist.targetDuration;
  m_isLive = !streamEnded;

  // 重建切片URL列表
  std::vector<std::string> newSegmentUrls;
  std::vector<std::string> trulyNewUrls;

  for (const auto &segment : newResult.mediaPlaylist.segments) {
    std::string segmentUrl = segment.url;
    if (segmentUrl.find("://") == std::string::npos) {
      segmentUrl = M3U8Parser::CombineUrl(newResult.baseUrl, segmentUrl);
    }
    newSegmentUrls.push_back(segmentUrl);

    // 检查是否是新切片（尚未下载过）
    if (m_downloadedSegmentUrls.find(segmentUrl) ==
        m_downloadedSegmentUrls.end()) {
      trulyNewUrls.push_back(segmentUrl);
    }
  }

  m_segmentUrls = newSegmentUrls;

  // 设置当前切片索引：跳过已经下载过的切片
  // 从后往前找第一个未下载的切片位置
  int newCount = 0;
  for (size_t i = 0; i < m_segmentUrls.size(); i++) {
    if (m_downloadedSegmentUrls.find(m_segmentUrls[i]) ==
        m_downloadedSegmentUrls.end()) {
      m_currentSegmentIndex = i;
      newCount = m_segmentUrls.size() - i;
      break;
    }
  }

  // 所有切片都已下载，将索引指向末尾（触发 reload 循环）
  if (newCount == 0) {
    m_currentSegmentIndex = m_segmentUrls.size();
  }

  DEBUG(TAG,
        "Live playlist reloaded: %zu segments (%d new), "
        "mediaSequence=%d, targetDuration=%d, endList=%d\n",
        m_segmentUrls.size(), newCount, newResult.mediaPlaylist.mediaSequence,
        m_liveTargetDuration, streamEnded);

  return newCount > 0;
}

void HLSClientImpl::downloadM3U8() {
  DEBUG(TAG, "Downloading M3U8 file: %s\n", m_m3u8Url.c_str());

  // 使用HttpClient下载M3U8文件内容
  HttpClient::Response response;
  if (!m_httpClient.get(m_m3u8Url, response)) {
    DEBUG(TAG, "Failed to download M3U8 file: %s\n", m_m3u8Url.c_str());

    // 发送网络错误事件
    Event event;
    event.type = EventType::NetworkError;
    event.msg = "Failed to download M3U8 file: " + m_m3u8Url;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_eventQueue.push_back(event);
    return;
  }

  if (response.code != 200) {
    DEBUG(TAG, "M3U8 download failed with HTTP code: %d\n", response.code);

    // 发送网络错误事件
    Event event;
    event.type = EventType::NetworkError;
    event.msg = "M3U8 download failed with HTTP code " +
                std::to_string(response.code) + ": " + m_m3u8Url;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_eventQueue.push_back(event);
    return;
  }

  DEBUG(TAG, "M3U8 downloaded successfully: %s (%zu bytes)\n",
        m_m3u8Url.c_str(), response.body.size());

  // 解析M3U8内容
  if (!parseM3U8(m_m3u8Url, response.body)) {
    // 解析失败，发送错误事件
    Event event;
    event.type = EventType::Error;
    event.msg = "Failed to parse M3U8 file";
    std::lock_guard<std::mutex> lock(m_mutex);
    m_eventQueue.push_back(event);
    return;
  }

  DEBUG(TAG, "M3U8 parsed successfully, type: %d\n",
        static_cast<int>(m_parseResult.type));

  // 根据解析类型发送不同的事件并回调消息
  if (m_parseResult.type == M3U8Parser::Type::MASTER) {
    Event event;
    event.type = EventType::MasterParsed;
    event.msg = m_m3u8Url;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_eventQueue.push_back(event);

    if (m_messageCallback != nullptr) {
      m_messageCallback(HLSMessageType::MasterParsed, m_m3u8Url);
    }
  } else if (m_parseResult.type == M3U8Parser::Type::MEDIA) {
    Event event;
    event.type = EventType::MediaParsed;
    event.msg = m_m3u8Url;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_eventQueue.push_back(event);

    if (m_messageCallback != nullptr) {
      m_messageCallback(HLSMessageType::MediaParsed, m_m3u8Url);
    }

    // 如果是直播流，通知上层
    if (m_isLive && m_messageCallback != nullptr) {
      m_messageCallback(HLSMessageType::LiveStreamStarted, m_m3u8Url);
    }
  }
}

void HLSClientImpl::seekSlice() {
  DEBUG(TAG, "Seeking slice, offset: %d\n", m_seekTime);

  // 执行跳转
  int segmentIndex = seekToTime(m_seekTime);
  if (segmentIndex >= 0) {
    DEBUG(TAG, "Seek to segment %d\n", segmentIndex);
  }

  Event event;
  event.type = EventType::SeekComplete;
  std::lock_guard<std::mutex> lock(m_mutex);
  m_eventQueue.push_back(event);
}

void HLSClientImpl::setState(State state) { m_state = state; }

void HLSClientImpl::handleEvent(const Event &event) {
  // 根据事件类型执行相应的处理逻辑
  switch (event.type) {
  case EventType::Init: {
    // 启动工作线程
    if (m_workerThread.joinable()) {
      stopWorker();
    }
    m_workerRunning = true;
    m_workerThread = std::thread(&HLSClientImpl::workerProc, this);
    setState(State::Ready);
    break;
  }

  case EventType::Play: {
    // 只有在 Ready 状态下才能处理播放事件
    if (m_state != State::Ready) {
      DEBUG(TAG, "Play event received but not in Ready state\n");
      break;
    }
    setState(State::Parsing);
    // 提交 M3U8 下载解析任务（内部会依次下载 Master 和 Media 播放列表）
    Task::SharedPtr m3u8Task =
        std::make_shared<Task>(std::bind(&HLSClientImpl::downloadM3U8, this));
    m_taskQueue.push(m3u8Task);
    break;
  }

  case EventType::Pause: {
    // 校验状态：只有在 Playing 状态下才能暂停
    if (m_state != State::Playing) {
      DEBUG(TAG, "not playing, ignore this pause\n");
    }
    m_httpClient.pause();
    setState(State::Paused);
    break;
  }

  case EventType::Resume: {
    // 校验状态：只有在 Paused 状态下才能恢复
    if (m_state != State::Paused) {
      DEBUG(TAG, "not paused, ignore this resume\n");
    }
    m_httpClient.resume();
    setState(State::Playing);
    break;
  }

  case EventType::Seek: {
    // 校验状态：只有在 Playing 状态下才能跳转
    if (m_state != State::Playing) {
      DEBUG(TAG, "Seek event received but not in Playing state\n");
      break;
    }
    m_isSeeking = true;
    m_httpClient.stop();
    setState(State::Seeking);
    Task::SharedPtr seekTask =
        std::make_shared<Task>(std::bind(&HLSClientImpl::seekSlice, this));
    m_taskQueue.push(seekTask);
    break;
  }

  case EventType::Stop: {
    DEBUG(TAG, "Stop event received\n");
    // 设置状态为 Stopped
    setState(State::Stopped);
    stopWorker();
    break;
  }

  case EventType::MasterParsed: {
    // Master Playlist 解析完成，需要继续下载媒体播放列表
    DEBUG(TAG, "MasterParsed: downloading media playlist\n");
    Task::SharedPtr mediaTask =
        std::make_shared<Task>(std::bind(&HLSClientImpl::downloadM3U8, this));
    m_taskQueue.push(mediaTask);
    break;
  }

  case EventType::MediaParsed: {
    // 媒体播放列表解析完成，开始下载切片
    DEBUG(TAG, "MediaParsed: starting slice download\n");
    setState(State::Playing);
    Task::SharedPtr sliceTask =
        std::make_shared<Task>(std::bind(&HLSClientImpl::downloadSlice, this));
    m_taskQueue.push(sliceTask);
    break;
  }

  case EventType::PlayComplete: {
    // 播放完成，切换到 Ended 状态
    DEBUG(TAG, "received play complete event\n");
    setState(State::Ended);
    if (m_messageCallback != nullptr) {
      m_messageCallback(HLSMessageType::Ended, "");
    }
    break;
  }

  case EventType::SliceDownloaded: {
    // 分片下载完成，记录日志
    DEBUG(TAG, "Slice file downloaded\n");
    break;
  }

  case EventType::SeekComplete: {
    m_isSeeking = false;
    // 校验状态：只有在 Seeking 状态下才能处理跳转完成事件
    if (m_state != State::Seeking) {
      DEBUG(TAG, "not seeking, SeekComplete Event ignore\n");
      break;
    }
    setState(State::Playing);
    Task::SharedPtr sliceTask =
        std::make_shared<Task>(std::bind(&HLSClientImpl::downloadSlice, this));
    m_taskQueue.push(sliceTask);
    break;
  }

  case EventType::NetworkError: {
    // 网络错误，切换到 Error 状态并停止工作线程
    DEBUG(TAG, "Network error, retry after 10 seconds\n");
    setState(State::Error);
    stopWorker();
    break;
  }

  default: {
    // 未知事件类型，忽略
    break;
  }
  }
}

std::string HLSClientImpl::extractBaseUrl(const std::string &url) {
  // 提取基础URL：最后一个/之前的部分
  size_t lastSlash = url.find_last_of('/');
  if (lastSlash != std::string::npos) {
    return url.substr(0, lastSlash + 1);
  }
  return url;
}

bool HLSClientImpl::parseM3U8(const std::string &url,
                              const std::string &content) {
  DEBUG(TAG, "Loading M3U8 from URL: %s\n", url.c_str());

  // 提取基础URL
  std::string baseUrl = extractBaseUrl(url);

  // 解析M3U8内容
  m_parseResult = m_parser.parse(content, baseUrl);

  if (m_parseResult.type == M3U8Parser::Type::UNKNOWN) {
    ERROR(TAG, "Failed to parse M3U8 file: %s\n",
          m_parser.getLastError().c_str());
    return false;
  }

  // 根据解析类型处理
  if (m_parseResult.type == M3U8Parser::Type::MASTER) {
    DEBUG(TAG, "Master playlist parsed, %zu streams found\n",
          m_parseResult.streams.size());
    // 对于主播放列表，通常选择第一个流或根据带宽选择
    if (!m_parseResult.streams.empty()) {
      // 这里选择第一个流，实际应用中可以基于带宽等条件选择
      std::string mediaUrl = m_parseResult.streams[0].url;
      DEBUG(TAG, "Selected stream: %s\n", mediaUrl.c_str());

      // 解析相对URL
      if (mediaUrl.find("://") == std::string::npos) {
        // 相对URL，需要合并
        mediaUrl = M3U8Parser::CombineUrl(baseUrl, mediaUrl);
        DEBUG(TAG, "Relative URL resolved to: %s\n", mediaUrl.c_str());
      }

      // 需要递归下载媒体播放列表
      m_m3u8Url = mediaUrl;
      Event event;
      event.type = EventType::MasterParsed;
      std::lock_guard<std::mutex> lock(m_mutex);
      m_eventQueue.push_back(event);
      return true; // 返回true，让downloadM3U8继续下载媒体播放列表
    }
    return false;
  } else if (m_parseResult.type == M3U8Parser::Type::MEDIA) {
    DEBUG(TAG, "Media playlist parsed, %zu segments found\n",
          m_parseResult.mediaPlaylist.segments.size());

    // 检测是否为直播流（没有 ENDLIST 标记即为直播）
    m_isLive = !m_parseResult.mediaPlaylist.endList;
    m_liveTargetDuration = m_parseResult.mediaPlaylist.targetDuration;
    m_downloadedSegmentUrls.clear();

    DEBUG(TAG, "Stream type: %s (targetDuration=%d, endList=%d)\n",
          m_isLive ? "LIVE" : "VOD", m_liveTargetDuration,
          m_parseResult.mediaPlaylist.endList);

    // 提取分片URL并解析相对路径
    m_segmentUrls.clear();
    m_totalDuration = 0.0;

    for (const auto &segment : m_parseResult.mediaPlaylist.segments) {
      std::string segmentUrl = segment.url;
      if (segmentUrl.find("://") == std::string::npos) {
        // 相对URL，需要合并
        segmentUrl = M3U8Parser::CombineUrl(m_parseResult.baseUrl, segmentUrl);
      }
      m_segmentUrls.push_back(segmentUrl);
      m_totalDuration += segment.duration;
    }

    m_currentSegmentIndex = 0;
    if (m_segmentUrls.empty()) {
      return false;
    }
    Event event;
    event.type = EventType::MediaParsed;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_eventQueue.push_back(event);
    DEBUG(TAG, "Total duration: %.2f seconds\n", m_totalDuration);
    DEBUG(TAG, "Total segments: %zu\n", m_segmentUrls.size());
    return true;
  }

  return false;
}

std::string HLSClientImpl::getNextSegmentUrl() {
  if (m_currentSegmentIndex >= m_segmentUrls.size()) {
    return "";
  }

  std::string url = m_segmentUrls[m_currentSegmentIndex];
  m_currentSegmentIndex++;

  return url;
}

int HLSClientImpl::seekToTime(int time) {
  // 将毫秒转换为秒
  double targetTime = time / 1000.0;

  if (targetTime < 0 || targetTime > m_totalDuration) {
    ERROR(TAG, "Seek time out of range: %.2f seconds (total: %.2f)\n",
          targetTime, m_totalDuration);
    return -1;
  }

  // 查找对应的分片索引
  double accumulatedTime = 0.0;
  for (size_t i = 0; i < m_parseResult.mediaPlaylist.segments.size(); i++) {
    const auto &segment = m_parseResult.mediaPlaylist.segments[i];
    accumulatedTime += segment.duration;

    if (accumulatedTime >= targetTime) {
      m_currentSegmentIndex = i;
      DEBUG(TAG, "Seek to segment %zu (time: %.2fs)\n", i, targetTime);
      return static_cast<int>(i);
    }
  }

  // 如果到末尾，设置到最后一片
  m_currentSegmentIndex = m_segmentUrls.size() - 1;
  return static_cast<int>(m_segmentUrls.size() - 1);
}