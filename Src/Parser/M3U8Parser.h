#ifndef M3U8_PARSER_H_
#define M3U8_PARSER_H_

#include <string>
#include <vector>
#include <map>

/**
 * @class M3U8Parser
 * @brief M3U8文件解析器，支持主播放列表和媒体播放列表的解析
 */
class M3U8Parser {
public:
    /**
     * @brief M3U8文件类型枚举
     */
    enum class Type {
        UNKNOWN,      ///< 未知类型
        MASTER,       ///< 主播放列表，包含多个流
        MEDIA         ///< 媒体播放列表，包含分片信息
    };

    /**
     * @brief 流信息结构体，用于主播放列表
     */
    struct StreamInfo {
        int programId = 1;           ///< 节目ID
        int bandwidth = 0;           ///< 带宽（bps）
        std::string codecs;          ///< 编解码器
        std::string resolution;      ///< 分辨率（如"1280x720"）
        std::string name;            ///< 流名称
        std::string url;             ///< 媒体播放列表URL
        double frameRate = 0.0;      ///< 帧率（可选）
        std::string hdcpLevel;       ///< HDCP级别（可选）
        std::string videoRange;      ///< 视频范围（可选）
        std::map<std::string, std::string> attributes; ///< 其他属性
    };

    /**
     * @brief 分片信息结构体，用于媒体播放列表
     */
    struct SegmentInfo {
        double duration = 0.0;       ///< 分片时长（秒）
        std::string url;             ///< 分片URL
        std::string title;           ///< 分片标题（可选）
        bool discontinuity = false;  ///< 是否不连续点（#EXT-X-DISCONTINUITY）
        std::string key;             ///< 解密密钥（可选）
        std::string iv;              ///< 初始化向量（可选）
        std::string byteRange;       ///< 字节范围（可选）
        std::map<std::string, std::string> attributes; ///< 其他属性
    };

    /**
     * @brief 媒体播放列表信息结构体
     */
    struct MediaPlaylistInfo {
        int version = 3;                     ///< M3U8版本
        std::string playlistType;            ///< 播放列表类型（VOD, EVENT）
        int targetDuration = 0;              ///< 目标时长（秒）
        int mediaSequence = 0;               ///< 媒体序列号
        bool endList = false;                ///< 是否结束列表
        std::vector<SegmentInfo> segments;   ///< 分片列表
        std::map<std::string, std::string> attributes; ///< 其他属性
    };

    /**
     * @brief 解析结果结构体
     */
    struct ParseResult {
        Type type = Type::UNKNOWN;           ///< 文件类型
        std::vector<StreamInfo> streams;     ///< 流信息列表（主播放列表）
        MediaPlaylistInfo mediaPlaylist;     ///< 媒体播放列表信息
        std::string baseUrl;                 ///< 基础URL（用于相对路径解析）
        std::map<std::string, std::string> globalAttributes; ///< 全局属性
    };

public:
    /**
     * @brief 默认构造函数
     */
    M3U8Parser() = default;

    /**
     * @brief 解析M3U8内容
     * @param content M3U8文件内容
     * @param baseUrl 基础URL（用于解析相对路径）
     * @return ParseResult 解析结果
     */
    ParseResult parse(const std::string& content, const std::string& baseUrl = "");

    /**
     * @brief 解析M3U8文件
     * @param filePath 文件路径
     * @param baseUrl 基础URL（用于解析相对路径）
     * @return ParseResult 解析结果
     */
    ParseResult parseFile(const std::string& filePath, const std::string& baseUrl = "");



    /**
     * @brief 获取最后解析的错误信息
     * @return std::string 错误信息
     */
    std::string getLastError() const { return m_lastError; }

private:
    /**
     * @brief 解析主播放列表
     * @param lines 文件行列表
     * @param result 解析结果
     * @return bool 是否成功
     */
    bool parseMasterPlaylist(const std::vector<std::string>& lines, ParseResult& result);

    /**
     * @brief 解析媒体播放列表
     * @param lines 文件行列表
     * @param result 解析结果
     * @return bool 是否成功
     */
    bool parseMediaPlaylist(const std::vector<std::string>& lines, ParseResult& result);

    /**
     * @brief 解析EXT-X-STREAM-INF行
     * @param line 行内容
     * @param nextLine 下一行（URL）
     * @param streamInfo 流信息结构体
     * @return bool 是否成功
     */
    bool parseStreamInfoLine(const std::string& line, const std::string& nextLine, StreamInfo& streamInfo);

    /**
     * @brief 解析EXTINF行
     * @param line 行内容
     * @param nextLine 下一行（URL）
     * @param segmentInfo 分片信息结构体
     * @return bool 是否成功
     */
    bool parseSegmentInfoLine(const std::string& line, const std::string& nextLine, SegmentInfo& segmentInfo);

    /**
     * @brief 解析属性键值对
     * @param line 行内容
     * @param attributes 属性映射表
     */
    void parseAttributes(const std::string& line, std::map<std::string, std::string>& attributes);

    /**
     * @brief 分割字符串
     * @param str 原始字符串
     * @param delimiter 分隔符
     * @return std::vector<std::string> 分割后的字符串列表
     */
    std::vector<std::string> splitString(const std::string& str, char delimiter);

    /**
     * @brief 去除字符串首尾空白字符
     * @param str 原始字符串
     * @return std::string 处理后的字符串
     */
    std::string trimString(const std::string& str);

    /**
     * @brief 检查字符串是否以指定前缀开始
     * @param str 原始字符串
     * @param prefix 前缀
     * @return bool 是否以指定前缀开始
     */
    bool startsWith(const std::string& str, const std::string& prefix);

    /**
     * @brief 合并URL
     * @param baseUrl 基础URL
     * @param relativeUrl 相对URL
     * @return std::string 合并后的完整URL
     */
    std::string combineUrl(const std::string& baseUrl, const std::string& relativeUrl);

public:
    /**
     * @brief 合并URL（静态方法，方便外部调用）
     * @param baseUrl 基础URL
     * @param relativeUrl 相对URL
     * @return std::string 合并后的完整URL
     */
    static std::string CombineUrl(const std::string& baseUrl, const std::string& relativeUrl);

private:
    std::string m_lastError; ///< 最后解析的错误信息
};

#endif // M3U8_PARSER_H_