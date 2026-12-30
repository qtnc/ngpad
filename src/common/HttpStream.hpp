#ifndef _____HTTP_STREAM_HPP
#define _____HTTP_STREAM_HPP
#include<functional>
#include<memory>
#include<string>
#include<utility>
#include<vector>

struct HttpStreamRequest {
std::string url, body; // POST
std::vector<std::pair<std::string, std::string>> headers;
int connectTimeout = 30000, timeout = 30000; // Milliseconds; timeout: longest time without receiving anything
};

struct HttpStreamResult {
int status = 0; // 0 if there was no response
std::string statusText;
std::string error; // Network error, empty if the whole response was received, whatever its status
};

// HTTP request whose response is given as soon as it arrives, even a few bytes at a time.
// wxWebRequest can't be used for that: with Storage_None, it only gives data when its buffer of 64 KB is full or the response is complete.
class HttpStream {
public:
typedef std::function<void(const std::string& data)> DataCallback;
typedef std::function<void(const HttpStreamResult& result)> EndCallback;

virtual ~HttpStream () = default;
// Nothing is called afterwards
virtual void Cancel () = 0;

// All must be used on the main thread, where the callbacks are called. The request goes on even if the returned object is forgotten.
// Null if the URL is invalid or if the request can't be started.
static std::shared_ptr<HttpStream> Start (const HttpStreamRequest& request, const DataCallback& onData, const EndCallback& onEnd);
};

#endif
