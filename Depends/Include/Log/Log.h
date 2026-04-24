#ifndef INFRA_LOG_LOG_H
#define INFRA_LOG_LOG_H

#include <string>

using namespace std;

enum LogLevel {
    LOG_LEVEL_FATAL = 0,
    LOG_LEVEL_ERROR,
    LOG_LEVEL_WARN,
    LOG_LEVEL_INFO,
    LOG_LEVEL_DEBUG
};


#define DEBUG(tag, fmt, ...) \
    printLog(LOG_LEVEL_DEBUG, tag, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

#define INFO(tag, fmt, ...) \
    printLog(LOG_LEVEL_INFO, tag, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

#define WARN(tag, fmt, ...) \
    printLog(LOG_LEVEL_WARN, tag, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

#define ERROR(tag, fmt, ...) \
    printLog(LOG_LEVEL_ERROR, tag, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

#define FATAL(tag, fmt, ...) \
    printLog(LOG_LEVEL_FATAL, tag, __FILE__, __LINE__, fmt, ##__VA_ARGS__)


void printLog(LogLevel level, const char* tag, const char* file, int line, const char* fmt, ...);
void setLogLevel(LogLevel level);
void setLogFilePath(string filePath);
void setLogWriteToFile(const bool isWriteToFile);
void setLogMaxLineSize(int size);

#endif