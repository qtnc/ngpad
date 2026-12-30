#ifndef _____AGENT_SESSION_HPP
#define _____AGENT_SESSION_HPP
#include "AgentConfig.hpp"
#include "AgentTools.hpp"
#include "AgentModels.hpp"
#include "AgentStream.hpp"
#include "AgentAttachment.hpp"
#include "../common/HttpStream.hpp"
#include <wx/webrequest.h>
#include<functional>
#include<memory>
#include<vector>

wxString GetWorkspaceName (const wxString& root);

// Token counts reported by the server (usage field), summed over all the requests of an exchange
struct TokenUsage {
long long input = 0, output = 0, cached = 0;
long long lastInput = 0; // Input tokens of the last request, i.e. the current size of the context
int requests = 0;
bool hasUsage = false, hasCached = false;
void Add (const nlohmann::json& usage);
nlohmann::json ToJson () const;
static TokenUsage FromJson (const nlohmann::json& j);
};

class AgentSession {
public:
typedef std::function<void(bool success, const wxString& text)> ResponseCallback;
// list is null in case of error
typedef AgentModels::Callback ModelListCallback;
typedef std::function<void(const std::string& name, const nlohmann::json& args, const ToolResult& result)> ToolCallCallback;
// Text written by the model before the end of the exchange. complete: false while it is being received, true for a text followed by tool calls.
// The final answer is only given complete to the ResponseCallback.
typedef std::function<void(const std::string& text, bool complete)> TextCallback;

private:
AgentConfig config;
wxString root;
std::string model, effort;
nlohmann::json messages;
wxWebRequest request; // Without streaming
std::shared_ptr<HttpStream> connection; // With streaming
bool busy = false; // A chat request is pending
bool toolsRunning = false; // Tool calls are being executed in their thread
ModelListCallback listing; // The user is waiting for the list of models
int listingId = 0;
std::shared_ptr<bool> alive;
std::shared_ptr<std::atomic<bool>> cancelled; // Cancellation of the current exchange, shared with the tool thread
std::shared_ptr<LuaEnvironment> luaEnv;
std::shared_ptr<SessionGrants> grants; // Kept by Clear, forgotten by Restore
ResponseCallback pendingCallback;
ToolCallCallback pendingToolCallback;
TextCallback pendingTextCallback;
std::shared_ptr<ChatStream> stream; // Answer being received
ToolContext::ConfirmCallback confirmCallback;
size_t exchangeStart = 0;
int toolIterations = 0;
TokenUsage usage, totalUsage;
std::string reasoning; // Of all the steps of the last exchange
std::string systemPrompt; // Computed once for a conversation, at the first request, and saved with it
bool systemPromptFrozen = false;

std::string BuildSystemPrompt (bool hasTools);
nlohmann::json BuildRequestBody ();
bool SendChatRequest ();
void OnChatResponse (const ChatStream& response, std::string error);
// Abandon the current chat request; nothing is called
void DropRequest ();
void HandleToolCalls (nlohmann::json message);
void OnToolCallsDone (const nlohmann::json& calls, const std::vector<ToolResult>& results, bool stopped);
void FailExchange (const std::string& error);

public:
AgentSession (const AgentConfig& config, const wxString& root);
~AgentSession ();

const AgentConfig& GetConfig () const { return config; }
const wxString& GetRoot () const { return root; }
const std::string& GetModel () const { return model; }
void SetModel (const std::string& m) { model = m; }
// Reasoning level chosen by the user or the configuration, empty for the default of the server
const std::string& GetEffort () const { return effort; }
// The one which is really sent: empty if the current model doesn't have the chosen level
std::string GetActiveEffort () const;
// Levels which can be chosen with the current model, empty if none or if the capabilities of the model aren't known
std::vector<std::string> GetEffortLevels () const;
void SetEffort (const std::string& e) { effort = e; }
bool IsBusy () const { return busy || toolsRunning || listing; }
const TokenUsage& GetLastUsage () const { return usage; }
// Text of the reasoning of the last exchange, empty if there is none
const std::string& GetLastReasoning () const { return reasoning; }
const TokenUsage& GetTotalUsage () const { return totalUsage; }
// Beginning of the answer being received, or which was when the exchange failed; empty if there is none
std::string GetPartialText () const { return stream? stream->GetContent() : std::string(); }
void SetConfirmCallback (const ToolContext::ConfirmCallback& callback) { confirmCallback = callback; }

void Clear ();
// History in the API format; while an exchange is in progress, only the completed exchanges if completedOnly
nlohmann::json GetMessages (bool completedOnly = true) const;
// System prompt of the conversation: computed from the configuration, the variables and the context files at the first call, then kept until Clear
const std::string& GetSystemPrompt ();
// Replace the conversation by a saved one. Lua globals and session grants of the previous one are forgotten.
// systemPrompt: the one saved with the conversation, reused as is; null to compute it again at the next request
bool Restore (const nlohmann::json& messages, const TokenUsage& total, const nlohmann::json& systemPrompt = nullptr);
bool UndoLastExchange (wxString* prompt = nullptr, AgentAttachments* attachments = nullptr);
bool Send (const wxString& prompt, const AgentAttachments& attachments, const ResponseCallback& callback, const ToolCallCallback& toolCallback = nullptr, const TextCallback& textCallback = nullptr);
// The callback is called at once if the list is in the cache. Otherwise the session is busy until the answer of the server.
void ListModels (const ModelListCallback& callback, bool forceRefresh = false);
// Get the list in background if it isn't in the cache, to know what the models can do. The session isn't busy meanwhile.
void UpdateModels ();
bool Cancel ();
};

#endif
