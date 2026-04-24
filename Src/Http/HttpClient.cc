#include "HttpClient.h"
#include "curl/curl.h"
#include "curl/easy.h"

#include <Log/Log.h>
#include <cstddef>

const char *HttpClient::TAG = "HttpClient";

HttpClient::HttpClient() {
  getGlobalInitializer();
  m_curl = curl_easy_init();
  m_headers = nullptr;
  m_timeout = 20;
  m_onDataCallback = nullptr;
  m_onProgressCallback = nullptr;
  m_onHeaderCallback = nullptr;
  m_isStop = false;
}

HttpClient::~HttpClient() {
  if (m_curl != nullptr) {
    curl_easy_cleanup(m_curl);
    m_curl = nullptr;
  }
  if (m_headers != nullptr) {
    clearHeaders();
  }
  m_timeout = 0;
}

void HttpClient::setHeaders(const std::vector<std::string> &headers) {
  if (m_headers != nullptr) {
    clearHeaders();
  }
  for (const std::string &header : headers) {
    m_headers = curl_slist_append(m_headers, header.c_str());
  }
}

void HttpClient::clearHeaders() {
  if (m_headers != nullptr) {
    curl_slist_free_all(m_headers);
    m_headers = nullptr;
  }
}

void HttpClient::setTimeout(int timeout) { m_timeout = timeout; }

void HttpClient::setOnDataCallback(OnBodyCallback callback) {
  m_onDataCallback = callback;
}

void HttpClient::setOnProgressCallback(OnProgressCallback callback) {
  m_onProgressCallback = callback;
}

void HttpClient::setOnHeaderCallback(OnHeaderCallback callback) {
  m_onHeaderCallback = callback;
}

void HttpClient::pause() {
  if (m_curl == nullptr) {
    ERROR(TAG, "pause: m_curl is nullptr");
    return;
  }
  curl_easy_pause(m_curl, CURLPAUSE_RECV);
}

void HttpClient::resume() {
  if (m_curl == nullptr) {
    ERROR(TAG, "resume: m_curl is nullptr");
    return;
  }
  curl_easy_pause(m_curl, CURLPAUSE_CONT);
}

void HttpClient::stop() {
  if (m_curl == nullptr) {
    ERROR(TAG, "stop: m_curl is nullptr");
    return;
  }
  m_isStop = true;
}

size_t HttpClient::WriteCallback(char *ptr, size_t size, size_t nmemb,
                                 void *userdata) {
  HttpClient *client = (HttpClient *)userdata;
  if (client->m_onDataCallback != nullptr) {
    return client->m_onDataCallback(ptr, size * nmemb);
  }

  client->m_buffer.append(ptr, size * nmemb);
  return size * nmemb;
}

int HttpClient::ProgressCallback(void *clientp, double dltotal, double dlnow,
                                 double ultotal, double ulnow) {
  HttpClient *client = (HttpClient *)clientp;
  if (client->m_onProgressCallback != nullptr) {
    return client->m_onProgressCallback(dltotal, dlnow, ultotal, ulnow);
  }
  if (client->m_isStop) {
    return -1;
  }
  return 0;
}

size_t HttpClient::HeaderCallback(char *buffer, size_t size, size_t nitems,
                                  void *userdata) {
  HttpClient *client = (HttpClient *)userdata;
  if (client->m_onHeaderCallback != nullptr) {
    return client->m_onHeaderCallback(buffer, size * nitems);
  }
  return size * nitems;
}

bool HttpClient::doGet(const std::string &url) {
  m_isStop = false;
  // curl_easy_setopt(m_curl, CURLOPT_VERBOSE, 1L);
  curl_easy_setopt(m_curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(m_curl, CURLOPT_HTTPHEADER, m_headers);
  curl_easy_setopt(m_curl, CURLOPT_TIMEOUT, m_timeout);
  curl_easy_setopt(m_curl, CURLOPT_POSTFIELDS, NULL);
  curl_easy_setopt(m_curl, CURLOPT_POST, 0L);
  curl_easy_setopt(m_curl, CURLOPT_HTTPGET, 1);
  curl_easy_setopt(m_curl, CURLOPT_FOLLOWLOCATION, 1);
  curl_easy_setopt(m_curl, CURLOPT_MAXREDIRS, 5);
  curl_easy_setopt(m_curl, CURLOPT_NOSIGNAL, 1);
  curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, WriteCallback);
  curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, this);
  curl_easy_setopt(m_curl, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(m_curl, CURLOPT_XFERINFOFUNCTION, ProgressCallback);
  curl_easy_setopt(m_curl, CURLOPT_XFERINFODATA, this);
  curl_easy_setopt(m_curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
  curl_easy_setopt(m_curl, CURLOPT_HEADERDATA, this);

  CURLcode res = curl_easy_perform(m_curl);

  if (res != CURLE_OK) {
    DEBUG(TAG, "Request failed: %s\n", curl_easy_strerror(res));
    return false;
  }

  double costTime;
  curl_easy_getinfo(m_curl, CURLINFO_TOTAL_TIME, &costTime);
  DEBUG(TAG, "Request completed in %f seconds\n", costTime);

  return true;
}

bool HttpClient::doPost(const std::string &url, const std::string &body) {
  m_isStop = false;
  curl_easy_setopt(m_curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(m_curl, CURLOPT_HTTPHEADER, m_headers);
  curl_easy_setopt(m_curl, CURLOPT_TIMEOUT, m_timeout);
  curl_easy_setopt(m_curl, CURLOPT_POST, 1);
  curl_easy_setopt(m_curl, CURLOPT_POSTFIELDS, body.c_str());
  curl_easy_setopt(m_curl, CURLOPT_POSTFIELDSIZE, body.size());
  curl_easy_setopt(m_curl, CURLOPT_FOLLOWLOCATION, 1);
  curl_easy_setopt(m_curl, CURLOPT_MAXREDIRS, 5);
  curl_easy_setopt(m_curl, CURLOPT_NOSIGNAL, 1);
  curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, WriteCallback);
  curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, this);
  curl_easy_setopt(m_curl, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(m_curl, CURLOPT_XFERINFOFUNCTION, ProgressCallback);
  curl_easy_setopt(m_curl, CURLOPT_XFERINFODATA, this);
  curl_easy_setopt(m_curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
  curl_easy_setopt(m_curl, CURLOPT_HEADERDATA, this);

  CURLcode res = curl_easy_perform(m_curl);
  if (res != CURLE_OK) {
    DEBUG(TAG, "Request failed: %s\n", curl_easy_strerror(res));
    return false;
  }

  double costTime;
  curl_easy_getinfo(m_curl, CURLINFO_TOTAL_TIME, &costTime);
  DEBUG(TAG, "Request completed in %f seconds\n", costTime);

  return true;
}

bool HttpClient::get(const std::string &url, Response &response) {
  m_onDataCallback = nullptr;
  m_onProgressCallback = nullptr;
  m_buffer.clear();
  if (!doGet(url)) {
    return false;
  }
  response.body = m_buffer;
  long httpCode = 0;
  curl_easy_getinfo(m_curl, CURLINFO_RESPONSE_CODE, &httpCode);
  response.code = httpCode;
  DEBUG(TAG, "HTTP response code: %ld\n", httpCode);
  return true;
}

bool HttpClient::post(const std::string &url, const std::string &body,
                      Response &response) {
  m_onDataCallback = nullptr;
  m_onProgressCallback = nullptr;
  m_buffer.clear();
  if (!doPost(url, body)) {
    return false;
  }
  response.body = m_buffer;
  long httpCode = 0;
  curl_easy_getinfo(m_curl, CURLINFO_RESPONSE_CODE, &httpCode);
  response.code = httpCode;
  DEBUG(TAG, "HTTP response code: %ld\n", httpCode);
  return true;
}

bool HttpClient::get(const std::string &url, std::string &response) {
  m_onDataCallback = nullptr;
  m_onProgressCallback = nullptr;
  m_buffer.clear();
  if (doGet(url)) {
    response = m_buffer;
    return true;
  }
  return false;
}

bool HttpClient::post(const std::string &url, const std::string &body,
                      std::string &response) {
  m_onDataCallback = nullptr;
  m_onProgressCallback = nullptr;

  m_buffer.clear();
  if (doPost(url, body)) {
    response = m_buffer;
    return true;
  }
  return false;
}

bool HttpClient::get(const std::string &url, OnBodyCallback callback) {
  m_onDataCallback = callback;
  m_onProgressCallback = nullptr;
  m_buffer.clear();

  return doGet(url);
}

bool HttpClient::post(const std::string &url, const std::string &body,
                      OnBodyCallback callback) {
  m_onDataCallback = callback;
  m_onProgressCallback = nullptr;
  m_buffer.clear();

  return doPost(url, body);
}

bool HttpClient::get(const std::string &url, OnBodyCallback callback, Response &response) {
  m_onDataCallback = callback;
  m_onProgressCallback = nullptr;
  m_buffer.clear();

  if (!doGet(url)) {
    return false;
  }
  long httpCode = 0;
  curl_easy_getinfo(m_curl, CURLINFO_RESPONSE_CODE, &httpCode);
  response.code = httpCode;
  response.body.clear(); // body may be empty if callback handled data
  DEBUG(TAG, "HTTP response code: %ld\n", httpCode);
  return true;
}
