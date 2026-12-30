#ifndef _____AGENT_REQUEST_HPP
#define _____AGENT_REQUEST_HPP
#include "AgentConfig.hpp"
#include <wx/webrequest.h>
#include<string>

// Request to the server of an agent, with its headers and timeout, not started yet. path is relative to the base URL.
// POST with a JSON body, or GET if body is empty. Check IsOk: the URL may be invalid.
wxWebRequest CreateAgentRequest (const AgentConfig& config, const std::string& path, const std::string& body = "");
// Body of a finished request, or error message
void ReadAgentResponse (const wxWebRequestEvent& e, std::string& body, std::string& error);

#endif
