/**
 * @file HLSClient.cc
 * @brief HLSClient 类的实现文件
 *
 * PIMPL 模式实现，所有方法委托给 HLSClientImpl。
 */

#include "HLSClient.h"
#include "HLSClientImpl.h"

HLSClient::HLSClient() : impl_(new HLSClientImpl()) {}

HLSClient::~HLSClient() { delete impl_; }

void HLSClient::init(const std::string &url) { impl_->init(url); }

void HLSClient::play() { impl_->play(); }

void HLSClient::pause() { impl_->pause(); }

void HLSClient::seek(int offset) { impl_->seek(offset); }

void HLSClient::stop() { impl_->stop(); }

void HLSClient::resume() { impl_->resume(); }

void HLSClient::setStreamCallback(const OnStreamCallback &callback) {
  impl_->setStreamCallback(callback);
}

void HLSClient::setMessageCallback(const OnMessageCallback &callback) {
  impl_->setMessageCallback(callback);
}

bool HLSClient::isLive() const { return impl_->isLive(); }

int HLSClient::getLiveTargetDuration() const {
  return impl_->getLiveTargetDuration();
}
