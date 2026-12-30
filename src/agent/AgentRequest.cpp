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
error = U(e.GetErrorDescription());
if (response.IsOk() && response.GetStatus()>0) {
error = format("HTTP {} {}: {}", response.GetStatus(), U(response.GetStatusText()), ExtractErrorMessage(ReadAll(response.GetStream())));
}
break;
case wxWebRequest::State_Completed: {
body = ReadAll(response.GetStream());
int status = response.GetStatus();
if (status<200 || status>=300) error = format("HTTP {} {}: {}", status, U(response.GetStatusText()), ExtractErrorMessage(body));
}break;
default: break;
}}
