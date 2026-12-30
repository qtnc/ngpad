#ifdef __WIN32
#include "HttpStream.hpp"
#include "wxUtils.hpp"
#include <wx/app.h>
#include <wx/base64.h>
#include <wx/uri.h>
#include <windows.h>
#include <winhttp.h>
#include<mutex>

#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#endif
#ifndef WINHTTP_DECOMPRESSION_FLAG_ALL
#define WINHTTP_DECOMPRESSION_FLAG_ALL 3
#endif
#ifndef WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL
#define WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL 133
#endif
#ifndef WINHTTP_PROTOCOL_FLAG_HTTP2
#define WINHTTP_PROTOCOL_FLAG_HTTP2 1
#endif
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

static void SetOption (HINTERNET handle, DWORD option, DWORD value) {
WinHttpSetOption(handle, option, &value, sizeof(value));
}

// With the same settings as wxWebSession
static HINTERNET GetSession () {
static HINTERNET session = nullptr;
if (session) return session;
session = WinHttpOpen(wxTheApp->GetAppName().wc_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
// Before Windows 8.1
if (!session) session = WinHttpOpen(wxTheApp->GetAppName().wc_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
if (!session) return nullptr;
SetOption(session, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, WINHTTP_PROTOCOL_FLAG_HTTP2);
SetOption(session, WINHTTP_OPTION_DECOMPRESSION, WINHTTP_DECOMPRESSION_FLAG_ALL);
return session;
}

static std::string GetErrorText (DWORD code) {
wchar_t* buffer = nullptr;
FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, GetModuleHandleW(L"winhttp.dll"), code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
wxString text = buffer? wxString(buffer).Trim() : wxString();
LocalFree(buffer);
return U(text.empty()? wxString::Format("WinHTTP %lu", code) : wxString::Format("%s (%lu)", text, code));
}

class WinHttpStream: public HttpStream, public std::enable_shared_from_this<WinHttpStream> {
private:
// Protects the handles and closed: WinHTTP calls OnStatus from its own threads, or directly from its functions
std::recursive_mutex mutex;
HINTERNET connection = nullptr, request = nullptr;
bool closed = false;
bool ended = false; // Main thread only: cancelled, or onEnd was called
std::string body, buffer;
HttpStreamResult result;
DataCallback onData;
EndCallback onEnd;

void CloseHandles () {
closed = true;
if (request) WinHttpCloseHandle(request);
if (connection) WinHttpCloseHandle(connection);
request = connection = nullptr;
}

void End (const std::string& error = "") {
if (closed) return;
result.error = error;
CloseHandles();
auto self = shared_from_this();
wxTheApp->CallAfter([self](){
if (self->ended) return;
self->ended = true;
self->onEnd(self->result);
});
}

void Check (BOOL success) {
if (!success) End(GetErrorText(GetLastError()));
}

void ReadHeaders () {
DWORD status = 0, size = sizeof(status);
if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) result.status = status;
wchar_t text[256];
size = sizeof(text);
if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_TEXT, WINHTTP_HEADER_NAME_BY_INDEX, text, &size, WINHTTP_NO_HEADER_INDEX)) result.statusText = U(wxString(text));
}

void OnStatus (DWORD status, void* info, DWORD length) {
std::lock_guard<std::recursive_mutex> lock(mutex);
if (closed) return;
switch(status) {
case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
Check(WinHttpReceiveResponse(request, nullptr));
break;
case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
ReadHeaders();
Check(WinHttpQueryDataAvailable(request, nullptr));
break;
case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE: {
// Never ask for more than what is available, as WinHttpReadData would wait for it
DWORD available = *static_cast<DWORD*>(info);
if (available==0) {
End();
break;
}
buffer.resize(available);
Check(WinHttpReadData(request, &buffer[0], available, nullptr));
}break;
case WINHTTP_CALLBACK_STATUS_READ_COMPLETE: {
if (length==0) {
End();
break;
}
auto self = shared_from_this();
wxTheApp->CallAfter([self, data = buffer.substr(0, length)](){ if (!self->ended) self->onData(data); });
Check(WinHttpQueryDataAvailable(request, nullptr));
}break;
case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
End(GetErrorText(static_cast<WINHTTP_ASYNC_RESULT*>(info)->dwError));
break;
}}

// context: a shared pointer allocated for the request, so that this object exists until the last notification
static void CALLBACK StatusCallback (HINTERNET handle, DWORD_PTR context, DWORD status, void* info, DWORD length) {
auto holder = reinterpret_cast<std::shared_ptr<WinHttpStream>*>(context);
if (!holder) return;
if (status==WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) {
delete holder;
return;
}
auto self = *holder;
self->OnStatus(status, info, length);
}

public:
WinHttpStream (const DataCallback& onData0, const EndCallback& onEnd0): onData(onData0), onEnd(onEnd0) {}

bool Open (const HttpStreamRequest& r) {
std::lock_guard<std::recursive_mutex> lock(mutex);
wxString url = U(r.url), headers;
URL_COMPONENTSW parts = {};
parts.dwStructSize = sizeof(parts);
parts.dwHostNameLength = parts.dwUserNameLength = parts.dwPasswordLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = -1;
if (!GetSession() || !WinHttpCrackUrl(url.wc_str(), 0, 0, &parts)) return false;
std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path;
if (parts.dwUrlPathLength) path.append(parts.lpszUrlPath, parts.dwUrlPathLength);
if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
bool authorization = false;
for (auto& [name, value]: r.headers) {
headers << U(name) << ": " << U(value) << "\r\n";
if (U(name).IsSameAs("Authorization", false)) authorization = true;
}
if (parts.dwUserNameLength && !authorization) {
auto credentials = (wxURI::Unescape(wxString(parts.lpszUserName, parts.dwUserNameLength)) + ":" + wxURI::Unescape(wxString(parts.lpszPassword, parts.dwPasswordLength))).utf8_str();
headers << "Authorization: Basic " << wxBase64Encode(credentials.data(), credentials.length()) << "\r\n";
}
connection = WinHttpConnect(GetSession(), host.c_str(), parts.nPort, 0);
if (connection) request = WinHttpOpenRequest(connection, L"POST", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, parts.nScheme==INTERNET_SCHEME_HTTPS? WINHTTP_FLAG_SECURE : 0);
if (!request) {
CloseHandles();
return false;
}
WinHttpSetTimeouts(request, r.connectTimeout, r.connectTimeout, r.timeout, r.timeout);
// Otherwise limited to 90 seconds
SetOption(request, WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, r.timeout);
body = r.body;
if (WINHTTP_INVALID_STATUS_CALLBACK==WinHttpSetStatusCallback(request, StatusCallback, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0)) {
CloseHandles();
return false;
}
// From now on, it is deleted when the handle is closed
auto context = reinterpret_cast<DWORD_PTR>(new std::shared_ptr<WinHttpStream>(shared_from_this()));
if (!WinHttpSetOption(request, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context))) {
delete reinterpret_cast<std::shared_ptr<WinHttpStream>*>(context);
CloseHandles();
return false;
}
if (!WinHttpSendRequest(request, headers.wc_str(), headers.length(), &body[0], body.size(), body.size(), context)) {
CloseHandles();
return false;
}
return true;
}

void Cancel () override {
ended = true;
std::lock_guard<std::recursive_mutex> lock(mutex);
if (!closed) CloseHandles();
}
};

std::shared_ptr<HttpStream> HttpStream::Start (const HttpStreamRequest& request, const DataCallback& onData, const EndCallback& onEnd) {
auto stream = std::make_shared<WinHttpStream>(onData, onEnd);
if (!stream->Open(request)) return nullptr;
return stream;
}
#endif
