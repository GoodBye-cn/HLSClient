#ifndef HLS_DEFINE_H_
#define HLS_DEFINE_H_

enum class HLSMessageType{
    Ended,
    MasterParsed,
    MediaParsed,
    LiveStreamStarted,
    NetworkError,
    ParseError,
    UnknownError
};

#endif // HLS_DEFINE_H_