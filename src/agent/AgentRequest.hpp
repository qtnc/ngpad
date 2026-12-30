#ifndef _____AGENT_REQUEST_HPP
#define _____AGENT_REQUEST_HPP
#include "AgentConfig.hpp"
#include "../common/HttpStream.hpp"
#include <wx/webrequest.h>
#include<functional>
#include<memory>
#include<string>

// Request to the server of an agent, with its headers and timeout, not started yet. path is relative to the base URL.
// POST with a JSON body, or GET if body is empty. Check IsOk: the URL may be invalid.
wxWebRequest CreateAgentRequest (const AgentConfig& config, const std::string& path, const std::string& body = "");
// Body of a finished request, or error message
void ReadAgentResponse (const wxWebRequestEvent& e, std::string& body, std::string& error);
// POST request whose response is received piece by piece, already started; null if the URL is invalid.
// onEnd: error is empty if everything was received and the server didn't answer with an error.
std::shared_ptr<HttpStream> StartAgentStream (const AgentConfig& config, const std::string& path, const std::string& body, const HttpStream::DataCallback& onData, const std::function<void(const std::string& error)>& onEnd);

#endif
