#ifndef HLS_CLIENT_H_
#define HLS_CLIENT_H_

#include <functional>
#include <string>

class HLSClientImpl;

/**
 * @enum HLSMessageType
 * @brief HLS 客户端消息类型枚举，用于回调通知上层应用
 */
enum class HLSMessageType {
  Ended,              ///< 播放结束（点播完成或直播收到 ENDLIST）
  MasterParsed,       ///< Master Playlist 解析完成
  MediaParsed,        ///< Media Playlist 解析完成
  LiveStreamStarted,  ///< 直播流开始
  NetworkError,       ///< 网络错误
  ParseError,         ///< 解析错误
  UnknownError        ///< 未知错误
};

/**
 * @class HLSClient
 * @brief HLS 客户端对外接口类（PIMPL 模式）
 *
 * 封装 HLSClientImpl 的实现细节，提供稳定的二进制兼容接口。
 * 支持点播（VOD）和直播（Live）流媒体的播放控制。
 *
 * 使用示例：
 * @code
 *   HLSClient client;
 *   client.setStreamCallback([](const char *data, size_t len) -> size_t {
 *     fwrite(data, 1, len, outputFile);
 *     return len;
 *   });
 *   client.setMessageCallback([](HLSMessageType type, const std::string &msg) {
 *     printf("Message: %d, %s\n", (int)type, msg.c_str());
 *   });
 *   client.init("https://example.com/stream.m3u8");
 *   client.play();
 *   // ... 接收数据 ...
 *   client.stop();
 * @endcode
 */
class HLSClient {
public:
  /// 流数据回调类型：接收 TS 分片原始数据
  using OnStreamCallback =
      std::function<size_t(const char *data, size_t size)>;
  /// 消息回调类型：接收 HLS 客户端状态消息
  using OnMessageCallback =
      std::function<void(const HLSMessageType type, const std::string &msg)>;

  /**
   * @brief 构造函数
   * @details 创建 HLSClientImpl 实例
   */
  HLSClient();

  /**
   * @brief 析构函数
   * @details 停止所有线程并释放资源
   */
  ~HLSClient();

  /**
   * @brief 初始化 HLS 客户端
   * @param url M3U8 文件的 URL 地址
   */
  void init(const std::string &url);

  /**
   * @brief 开始播放
   * @details 解析 M3U8 文件并开始下载 TS 分片
   */
  void play();

  /**
   * @brief 暂停播放
   * @details 暂停当前的分片下载
   */
  void pause();

  /**
   * @brief 跳转到指定时间点
   * @param offset 跳转的时间偏移量（毫秒）
   */
  void seek(int offset);

  /**
   * @brief 停止播放
   * @details 停止所有下载线程并清理资源
   */
  void stop();

  /**
   * @brief 恢复播放
   * @details 从暂停状态恢复下载
   */
  void resume();

  /**
   * @brief 设置流数据回调
   * @param callback 回调函数，接收 TS 分片数据
   */
  void setStreamCallback(const OnStreamCallback &callback);

  /**
   * @brief 设置消息回调
   * @param callback 回调函数，接收 HLS 状态消息
   */
  void setMessageCallback(const OnMessageCallback &callback);

  /**
   * @brief 判断当前是否为直播流
   * @return true 直播流，false 点播
   */
  bool isLive() const;

  /**
   * @brief 获取直播目标时长
   * @return 直播 TARGETDURATION（秒），点播时返回 0
   */
  int getLiveTargetDuration() const;

private:
  HLSClientImpl *impl_;      ///< 指向实现类的指针（PIMPL）
};

#endif // HLS_CLIENT_H_
