#include "AgentRequest.hpp"
#include "../app/App.hpp"
#include "../app/WebRequester.hpp"
#include "../common/println.hpp"

using json = nlohmann::json;

static std::string ReadAll (wxInputStream* in) {
std::string data;
if (!in) return data;
char buf[4096];
while (in->CanRead()) {
in->Read(buf, sizeof(buf));
size_t n = in->LastRead();
if (n<=0) break;
data.append(buf, n);
}
return data;
}

static std::string ExtractErrorMessage (const std::string& body) {
try {
json j = json::parse(body);
if (j.contains("error")) {
auto& err = j["error"];
if (err.is_string()) return err.get<std::string>();
if (err.is_object() && err.contains("message") && err["message"].is_string()) return err["message"].get<std::string>();
}
} catch (...) {}
return body.substr(0, 500);
}

static std::string MakeStatusError (int status, const std::string& text, const std::string& body) {
return format("HTTP {} {}: {}", status, text, ExtractErrorMessage(body));
}

wxWebRequest CreateAgentRequest (const AgentConfig& config, const std::string& path, const std::string& body) {
auto& requester = WebRequester::Get();
wxWebRequest request = requester.Create(U(config.url + path), body.empty()? "GET" : "POST");
if (!request.IsOk()) return request;
for (auto& [key, value]: config.headers.items()) {
if (value.is_string()) request.SetHeader(U(key), U(value.get<std::string>()));
}
request.SetTimeouts(30000, config.timeout * 1000L);
if (!body.empty()) requester.SetBody(request, "application/json", body);
return request;
}

void ReadAgentResponse (const wxWebRequestEvent& e, std::string& body, std::string& error) {
auto response = e.GetResponse();
switch(e.GetState()) {
case wxWebRequest::State_Cancelled:
error = GetTranslation("AgentRequestCancelled");
break;
case wxWebRequest::State_Failed:
case wxWebRequest::State_Unauthorized:
error = U(e.GetErrorDescription());
if (response.IsOk() && response.GetStatus()>0) {
error = MakeStatusError(response.GetStatus(), U(response.GetStatusText()), ReadAll(response.GetStream()));
}
break;
case wxWebRequest::State_Completed: {
body = ReadAll(response.GetStream());
int status = response.GetStatus();
if (status<200 || status>=300) error = MakeStatusError(status, U(response.GetStatusText()), body);
}break;
default: break;
}}

std::shared_ptr<HttpStream> StartAgentStream (const AgentConfig& config, const std::string& path, const std::string& body, const HttpStream::DataCallback& onData, const std::function<void(const std::string& error)>& onEnd) {
HttpStreamRequest request;
request.url = config.url + path;
request.body = body;
request.headers.emplace_back("Content-Type", "application/json");
for (auto& [key, value]: config.headers.items()) if (value.is_string()) request.headers.emplace_back(key, value.get<std::string>());
request.timeout = config.timeout * 1000;
// The beginning of the response, which tells what the error is
auto start = std::make_shared<std::string>();
return HttpStream::Start(request, [start, onData](const std::string& data){
if (start->size()<65536) *start += data;
onData(data);
}, [start, onEnd](const HttpStreamResult& result){
if (!result.error.empty()) onEnd(result.error);
else if (result.status<200 || result.status>=300) onEnd(MakeStatusError(result.status, result.statusText, *start));
else onEnd("");
});
}
