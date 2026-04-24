#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include "Log/Log.h"
#include <curl/curl.h>

#include <functional>
#include <string>
#include <vector>

class HttpClient {
public:
  using OnHeaderCallback = std::function<size_t(char *data, size_t len)>;
  using OnBodyCallback = std::function<size_t(char *data, size_t len)>;
  using OnProgressCallback = std::function<int(double dltotal, double dlnow,
                                               double ultotal, double ulnow)>;

  struct Response {
    long code;
    std::string body;
  };

  HttpClient();
  ~HttpClient();

  HttpClient(const HttpClient &) = delete;
  HttpClient &operator=(const HttpClient &) = delete;

  void setHeaders(const std::vector<std::string> &headers);
  void clearHeaders();
  void setTimeout(int timeout);

  void setOnDataCallback(OnBodyCallback callback);
  void setOnProgressCallback(OnProgressCallback callback);
  void setOnHeaderCallback(OnHeaderCallback callback);

  /**
   * HTTP GET and POST methods with response object
   * @param url request url
   * @param response response object to store the result
   * @return true if success, false otherwise
   */
  bool get(const std::string &url, Response &response);

  /**
   * HTTP POST method with response object
   * @param url request url
   * @param body request body
   * @param response response object to store the result
   * @return true if success, false otherwise
   */
  bool post(const std::string &url, const std::string &body,
            Response &response);

  /**
   * HTTP GET with callback and response object
   * @param url request url
   * @param callback callback function to handle the response data
   * @param response response object to store the HTTP status code (body may be empty)
   * @return true if success, false otherwise
   */
  bool get(const std::string &url, OnBodyCallback callback, Response &response);

  /**
   * HTTP GET and POST methods with response string
   * @param url request url
   * @param response response string to store the result
   * @return true if success, false otherwise
   */
  bool get(const std::string &url, std::string &response);

  /**
   * HTTP POST method with response string
   * @param url request url
   * @param body request body
   * @param response response string to store the result
   * @return true if success, false otherwise
   */
  bool post(const std::string &url, const std::string &body,
            std::string &response);
  /**
   * HTTP GET and POST methods with callback
   * @param url request url
   * @param callback callback function to handle the response
   * @return true if success, false otherwise
   */
  bool get(const std::string &url, OnBodyCallback callback);

  /**
   * HTTP POST method with callback
   * @param url request url
   * @param body request body
   * @param callback callback function to handle the response
   * @return true if success, false otherwise
   */
  bool post(const std::string &url, const std::string &body,
            OnBodyCallback callback);

  /**
   * Pause the HTTP request
   */
  void pause();

  /**
   * Resume the HTTP request
   */
  void resume();

  /**
   * Stop the HTTP request
   */
  void stop();

protected:
  bool doGet(const std::string &url);
  bool doPost(const std::string &url, const std::string &body);

private:
  static size_t WriteCallback(char *ptr, size_t size, size_t nmemb,
                              void *userdata);

  static int ProgressCallback(void *clientp, double dltotal, double dlnow,
                              double ultotal, double ulnow);

  static size_t HeaderCallback(char *buffer, size_t size, size_t nitems,
                               void *userdata);

  OnBodyCallback m_onDataCallback;
  OnProgressCallback m_onProgressCallback;
  OnHeaderCallback m_onHeaderCallback;

private:
  CURL *m_curl;
  struct curl_slist *m_headers;
  int m_timeout;
  bool m_isStop;
  std::string m_buffer;

  const static char *TAG;

  // 全局初始化器（RAII 管理）
  class CurlGlobalInitializer {
  public:
    CurlGlobalInitializer() {
      CURLcode res = curl_global_init(CURL_GLOBAL_DEFAULT);
      if (res != CURLE_OK) {
        ERROR("CurlGlobalInitializer", "curl_global_init failed");
      }
    }

    ~CurlGlobalInitializer() { curl_global_cleanup(); }
  };

  // 静态成员：在第一次访问时初始化，且只初始化一次
  static const CurlGlobalInitializer &getGlobalInitializer() {
    static const CurlGlobalInitializer initializer; // 线程安全的初始化
    return initializer;
  }
};

#endif // HTTP_CLIENT_H