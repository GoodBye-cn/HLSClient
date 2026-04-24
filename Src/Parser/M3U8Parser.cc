/**
 * @file M3U8Parser.cc
 * @brief M3U8文件解析器实现
 */

#include "Parser/M3U8Parser.h"

#include <Log/Log.h>

#include <fstream>
#include <sstream>
#include <cctype>

using namespace std;

// 日志标签
static const char* TAG = "M3U8Parser";

M3U8Parser::ParseResult M3U8Parser::parse(const std::string& content, const std::string& baseUrl) {
    ParseResult result;
    result.baseUrl = baseUrl;
    m_lastError.clear();

    // 分割行
    vector<string> lines;
    istringstream stream(content);
    string line;
    while (getline(stream, line)) {
        line = trimString(line);
        if (!line.empty()) {
            lines.push_back(line);
        }
    }

    if (lines.empty()) {
        m_lastError = "Empty M3U8 content";
        return result;
    }

    // 检查是否为M3U8文件
    if (lines[0] != "#EXTM3U") {
        m_lastError = "Invalid M3U8 file: missing #EXTM3U tag";
        return result;
    }

    // 判断文件类型
    bool isMaster = false;
    bool isMedia = false;
    
    for (const auto& line : lines) {
        if (startsWith(line, "#EXT-X-STREAM-INF")) {
            isMaster = true;
            break;
        }
        if (startsWith(line, "#EXTINF")) {
            isMedia = true;
            break;
        }
    }

    if (isMaster && !isMedia) {
        result.type = Type::MASTER;
        if (!parseMasterPlaylist(lines, result)) {
            m_lastError = "Failed to parse master playlist";
        }
    } else if (isMedia) {
        result.type = Type::MEDIA;
        if (!parseMediaPlaylist(lines, result)) {
            m_lastError = "Failed to parse media playlist";
        }
    } else {
        m_lastError = "Unknown M3U8 type";
    }

    return result;
}

M3U8Parser::ParseResult M3U8Parser::parseFile(const std::string& filePath, const std::string& baseUrl) {
    ParseResult result;
    m_lastError.clear();

    ifstream file(filePath);
    if (!file.is_open()) {
        m_lastError = "Failed to open file: " + filePath;
        return result;
    }

    string content((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
    file.close();

    return parse(content, baseUrl);
}

bool M3U8Parser::parseMasterPlaylist(const std::vector<std::string>& lines, ParseResult& result) {
    StreamInfo currentStream;
    bool expectUrl = false;
    
    for (size_t i = 0; i < lines.size(); i++) {
        const string& line = lines[i];
        
        if (startsWith(line, "#EXT-X-STREAM-INF")) {
            // 解析流信息
            currentStream = StreamInfo();
            string nextLine = (i + 1 < lines.size()) ? lines[i + 1] : "";
            
            if (!parseStreamInfoLine(line, nextLine, currentStream)) {
                DEBUG(TAG, "Failed to parse stream info: %s\n", line.c_str());
                continue;
            }
            
            result.streams.push_back(currentStream);
            expectUrl = false;
            i++; // 跳过下一行（URL）
        }
        else if (startsWith(line, "#EXT-X-MEDIA")) {
            // 媒体信息，暂时跳过
            continue;
        }
        else if (!startsWith(line, "#")) {
            // URL行，可能已经被解析
            continue;
        }
    }
    
    return !result.streams.empty();
}

bool M3U8Parser::parseMediaPlaylist(const std::vector<std::string>& lines, ParseResult& result) {
    MediaPlaylistInfo& playlist = result.mediaPlaylist;
    SegmentInfo currentSegment;
    bool inSegment = false;
    
    for (size_t i = 0; i < lines.size(); i++) {
        const string& line = lines[i];
        
        if (startsWith(line, "#EXT-X-VERSION")) {
            // 解析版本
            size_t pos = line.find(':');
            if (pos != string::npos) {
                string versionStr = line.substr(pos + 1);
                playlist.version = stoi(versionStr);
            }
        }
        else if (startsWith(line, "#EXT-X-PLAYLIST-TYPE")) {
            // 解析播放列表类型
            size_t pos = line.find(':');
            if (pos != string::npos) {
                playlist.playlistType = trimString(line.substr(pos + 1));
            }
        }
        else if (startsWith(line, "#EXT-X-TARGETDURATION")) {
            // 解析目标时长
            size_t pos = line.find(':');
            if (pos != string::npos) {
                string durationStr = line.substr(pos + 1);
                playlist.targetDuration = stoi(durationStr);
            }
        }
        else if (startsWith(line, "#EXT-X-MEDIA-SEQUENCE")) {
            // 解析媒体序列号
            size_t pos = line.find(':');
            if (pos != string::npos) {
                string seqStr = line.substr(pos + 1);
                playlist.mediaSequence = stoi(seqStr);
            }
        }
        else if (startsWith(line, "#EXT-X-ENDLIST")) {
            // 结束列表标记
            playlist.endList = true;
        }
        else if (startsWith(line, "#EXTINF")) {
            // 解析分片信息
            currentSegment = SegmentInfo();
            string nextLine = (i + 1 < lines.size()) ? lines[i + 1] : "";
            
            if (!parseSegmentInfoLine(line, nextLine, currentSegment)) {
                DEBUG(TAG, "Failed to parse segment info: %s\n", line.c_str());
                continue;
            }
            
            inSegment = true;
        }
        else if (startsWith(line, "#EXT-X-DISCONTINUITY")) {
            // 不连续点标记
            if (inSegment) {
                currentSegment.discontinuity = true;
            }
        }
        else if (startsWith(line, "#EXT-X-KEY")) {
            // 解密密钥，暂时跳过
            continue;
        }
        else if (startsWith(line, "#EXT-X-BYTERANGE")) {
            // 字节范围，暂时跳过
            continue;
        }
        else if (!startsWith(line, "#") && inSegment) {
            // URL行，添加到当前分片
            currentSegment.url = combineUrl(result.baseUrl, line);
            playlist.segments.push_back(currentSegment);
            inSegment = false;
        }
    }
    
    return !playlist.segments.empty();
}

bool M3U8Parser::parseStreamInfoLine(const std::string& line, const std::string& nextLine, StreamInfo& streamInfo) {
    // 提取属性部分
    size_t pos = line.find(':');
    if (pos == string::npos) {
        return false;
    }
    
    string attrStr = line.substr(pos + 1);
    parseAttributes(attrStr, streamInfo.attributes);
    
    // 解析已知属性
    auto it = streamInfo.attributes.find("PROGRAM-ID");
    if (it != streamInfo.attributes.end()) {
        streamInfo.programId = stoi(it->second);
    }
    
    it = streamInfo.attributes.find("BANDWIDTH");
    if (it != streamInfo.attributes.end()) {
        streamInfo.bandwidth = stoi(it->second);
    }
    
    it = streamInfo.attributes.find("CODECS");
    if (it != streamInfo.attributes.end()) {
        streamInfo.codecs = it->second;
        // 去除引号
        if (streamInfo.codecs.front() == '"' && streamInfo.codecs.back() == '"') {
            streamInfo.codecs = streamInfo.codecs.substr(1, streamInfo.codecs.length() - 2);
        }
    }
    
    it = streamInfo.attributes.find("RESOLUTION");
    if (it != streamInfo.attributes.end()) {
        streamInfo.resolution = it->second;
    }
    
    it = streamInfo.attributes.find("NAME");
    if (it != streamInfo.attributes.end()) {
        streamInfo.name = it->second;
    }
    
    it = streamInfo.attributes.find("FRAME-RATE");
    if (it != streamInfo.attributes.end()) {
        streamInfo.frameRate = stod(it->second);
    }
    
    it = streamInfo.attributes.find("HDCP-LEVEL");
    if (it != streamInfo.attributes.end()) {
        streamInfo.hdcpLevel = it->second;
    }
    
    it = streamInfo.attributes.find("VIDEO-RANGE");
    if (it != streamInfo.attributes.end()) {
        streamInfo.videoRange = it->second;
    }
    
    // 设置URL
    if (!nextLine.empty() && !startsWith(nextLine, "#")) {
        streamInfo.url = combineUrl("", nextLine);
    }
    
    return true;
}

bool M3U8Parser::parseSegmentInfoLine(const std::string& line, const std::string& nextLine, SegmentInfo& segmentInfo) {
    // 格式: #EXTINF:<duration>,[<title>]
    size_t pos = line.find(':');
    if (pos == string::npos) {
        return false;
    }
    
    string infoStr = line.substr(pos + 1);
    
    // 分割时长和标题
    size_t commaPos = infoStr.find(',');
    if (commaPos != string::npos) {
        string durationStr = infoStr.substr(0, commaPos);
        segmentInfo.duration = stod(durationStr);
        segmentInfo.title = infoStr.substr(commaPos + 1);
    } else {
        segmentInfo.duration = stod(infoStr);
    }
    
    // 设置URL
    if (!nextLine.empty() && !startsWith(nextLine, "#")) {
        segmentInfo.url = combineUrl("", nextLine);
    }
    
    return true;
}

void M3U8Parser::parseAttributes(const std::string& line, std::map<std::string, std::string>& attributes) {
    vector<string> pairs = splitString(line, ',');
    
    for (const auto& pair : pairs) {
        size_t eqPos = pair.find('=');
        if (eqPos != string::npos) {
            string key = trimString(pair.substr(0, eqPos));
            string value = trimString(pair.substr(eqPos + 1));
            
            // 去除引号
            if (!value.empty() && value.front() == '"' && value.back() == '"') {
                value = value.substr(1, value.length() - 2);
            }
            
            attributes[key] = value;
        }
    }
}

std::vector<std::string> M3U8Parser::splitString(const std::string& str, char delimiter) {
    vector<string> result;
    stringstream ss(str);
    string item;
    
    while (getline(ss, item, delimiter)) {
        result.push_back(trimString(item));
    }
    
    return result;
}

std::string M3U8Parser::trimString(const std::string& str) {
    size_t start = str.find_first_not_of(" \t\r\n");
    if (start == string::npos) {
        return "";
    }
    
    size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

bool M3U8Parser::startsWith(const std::string& str, const std::string& prefix) {
    return str.compare(0, prefix.length(), prefix) == 0;
}

std::string M3U8Parser::combineUrl(const std::string& baseUrl, const std::string& relativeUrl) {
    if (relativeUrl.empty()) {
        return baseUrl;
    }
    
    // 如果已经是完整URL，直接返回
    if (relativeUrl.find("://") != string::npos) {
        return relativeUrl;
    }
    
    // 如果baseUrl为空，返回相对URL
    if (baseUrl.empty()) {
        return relativeUrl;
    }
    
    // 简单合并：如果relativeUrl以/开头，则附加到baseUrl的域名后
    // 否则附加到baseUrl的路径后
    // 这里实现一个简单的版本，实际项目中可能需要更复杂的URL处理
    
    if (relativeUrl[0] == '/') {
        // 从baseUrl提取协议和域名
        size_t pos = baseUrl.find("://");
        if (pos != string::npos) {
            size_t slashPos = baseUrl.find('/', pos + 3);
            if (slashPos != string::npos) {
                return baseUrl.substr(0, slashPos) + relativeUrl;
            }
        }
    }
    
    // 否则，将relativeUrl附加到baseUrl的路径部分
    size_t lastSlash = baseUrl.find_last_of('/');
    if (lastSlash != string::npos && lastSlash >= baseUrl.find("://") + 3) {
        return baseUrl.substr(0, lastSlash + 1) + relativeUrl;
    }
    
    return baseUrl + "/" + relativeUrl;
}



std::string M3U8Parser::CombineUrl(const std::string& baseUrl, const std::string& relativeUrl) {
    if (relativeUrl.empty()) {
        return baseUrl;
    }
    
    // 如果relativeUrl已经是绝对URL，直接返回
    if (relativeUrl.find("://") != std::string::npos) {
        return relativeUrl;
    }
    
    // 如果baseUrl为空，直接返回relativeUrl
    if (baseUrl.empty()) {
        return relativeUrl;
    }
    
    // 如果relativeUrl以"//"开头，表示协议相对URL
    if (relativeUrl.size() >= 2 && relativeUrl[0] == '/' && relativeUrl[1] == '/') {
        size_t protocolEnd = baseUrl.find("://");
        if (protocolEnd != std::string::npos) {
            return baseUrl.substr(0, protocolEnd + 1) + relativeUrl;
        }
        return relativeUrl;
    }
    
    // 如果relativeUrl以"/"开头，表示根相对URL
    if (relativeUrl[0] == '/') {
        size_t protocolEnd = baseUrl.find("://");
        if (protocolEnd != std::string::npos) {
            size_t pathStart = baseUrl.find('/', protocolEnd + 3);
            if (pathStart != std::string::npos) {
                return baseUrl.substr(0, pathStart) + relativeUrl;
            }
            return baseUrl + relativeUrl;
        }
        return relativeUrl;
    }
    
    // 否则，将relativeUrl附加到baseUrl的路径部分
    size_t lastSlash = baseUrl.find_last_of('/');
    if (lastSlash != std::string::npos && lastSlash >= baseUrl.find("://") + 3) {
        return baseUrl.substr(0, lastSlash + 1) + relativeUrl;
    }
    
    return baseUrl + "/" + relativeUrl;
}