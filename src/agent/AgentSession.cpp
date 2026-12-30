#include "AgentSession.hpp"
#include "AgentConversation.hpp"
#include "AgentRequest.hpp"
#include "../app/App.hpp"
#include "../app/WebRequester.hpp"
#include "../common/println.hpp"
#include "../common/stringUtils.hpp"
#include<thread>
#include<algorithm>
#include <wx/filename.h>

using json = nlohmann::json;

wxString GetWorkspaceName (const wxString& root) {
auto dirs = wxFileName::DirName(root).GetDirs();
return dirs.empty()? root : dirs.Last();
}

static long long GetCount (const json& obj, const char* key, bool* found = nullptr) {
auto it = obj.find(key);
if (it==obj.end() || !it->is_number()) return 0;
if (found) *found = true;
return it->get<long long>();
}

void TokenUsage::Add (const json& u) {
requests++;
if (!u.is_object()) return;
hasUsage = true;
// OpenAI chat completions format; input_tokens / output_tokens (Responses API) are also accepted
lastInput = GetCount(u, "prompt_tokens") + GetCount(u, "input_tokens");
input += lastInput;
output += GetCount(u, "completion_tokens") + GetCount(u, "output_tokens");
bool found = false;
auto details = u.find("prompt_tokens_details");
if (details!=u.end() && details->is_object()) cached += GetCount(*details, "cached_tokens", &found);
// DeepSeek
cached += GetCount(u, "prompt_cache_hit_tokens", &found);
if (found) hasCached = true;
}

json TokenUsage::ToJson () const {
return { {"input", input}, {"output", output}, {"cached", cached}, {"lastInput", lastInput}, {"requests", requests}, {"hasUsage", hasUsage}, {"hasCached", hasCached} };
}

TokenUsage TokenUsage::FromJson (const json& j) {
TokenUsage u;
if (!j.is_object()) return u;
u.input = GetCount(j, "input");
u.output = GetCount(j, "output");
u.cached = GetCount(j, "cached");
u.lastInput = GetCount(j, "lastInput");
u.requests = GetCount(j, "requests");
u.hasUsage = j.value("hasUsage", false);
u.hasCached = j.value("hasCached", false);
return u;
}

AgentSession::AgentSession (const AgentConfig& cfg, const wxString& root0):
config(cfg), root(root0), model(cfg.model), effort(cfg.effort), messages(json::array()), alive(std::make_shared<bool>(true)),
cancelled(std::make_shared<std::atomic<bool>>(false)), luaEnv(std::make_shared<LuaEnvironment>()), grants(std::make_shared<SessionGrants>())
{
// Variables known when the conversation is created (${date}, ${root}...); those of the system prompt are replaced when it is computed
AgentConfig::ExpandConversationVariables(config.headers, root);
AgentConfig::ExpandConversationVariables(config.extraBody, root);
}

AgentSession::~AgentSession () {
*alive = false;
*cancelled = true;
DropRequest();
}

void AgentSession::DropRequest () {
if (busy && connection) connection->Cancel();
else if (busy) WebRequester::Get().Abort(request);
busy = false;
connection = nullptr;
request = wxWebRequest();
}

void AgentSession::Clear () {
if (IsBusy()) {
// Silently drop the pending request or tool calls: their callbacks would write into the cleared conversation
*alive = false;
alive = std::make_shared<bool>(true);
*cancelled = true;
DropRequest();
toolsRunning = false;
listing = nullptr;
}
stream = nullptr;
messages = json::array();
// A new conversation: the system prompt will be computed again, with the current date and context files
systemPromptFrozen = false;
systemPrompt.clear();
// Globals defined by Lua scripts are forgotten
luaEnv = std::make_shared<LuaEnvironment>();
totalUsage = TokenUsage();
}

json AgentSession::GetMessages (bool completedOnly) const {
// Asking for the list of models isn't an exchange
if (!completedOnly || !(busy || toolsRunning) || exchangeStart>=messages.size()) return messages;
return json(messages.begin(), messages.begin() +exchangeStart);
}

bool AgentSession::Restore (const json& saved, const TokenUsage& total, const json& savedSystemPrompt) {
if (IsBusy() || !saved.is_array()) return false;
messages = saved;
systemPromptFrozen = savedSystemPrompt.is_string();
systemPrompt = systemPromptFrozen? savedSystemPrompt.get<std::string>() : std::string();
luaEnv = std::make_shared<LuaEnvironment>();
// What was allowed in a conversation isn't in another one
grants = std::make_shared<SessionGrants>();
totalUsage = total;
usage = TokenUsage();
return true;
}

bool AgentSession::UndoLastExchange (wxString* prompt, AgentAttachments* attachments) {
if (IsBusy()) return false;
for (size_t i=messages.size(); i-->0; ) {
if (messages[i].value("role", "")!="user") continue;
json content = messages[i].value("content", json());
if (prompt) *prompt = U(GetContentText(content));
if (attachments) *attachments = GetContentAttachments(content);
messages.erase(messages.begin() +i, messages.end());
return true;
}
return false;
}

bool AgentSession::Cancel () {
if (toolsRunning) {
// The tool thread stops after the current tool; a running command is killed
*cancelled = true;
return true;
}
if (listing) {
// The request itself goes on: its result will be useful later, or to another window
auto callback = std::move(listing);
listing = nullptr;
callback(nullptr, MSG("AgentRequestCancelled"));
return true;
}
if (!busy) return false;
DropRequest();
FailExchange(GetTranslation("AgentRequestCancelled"));
return true;
}

// ${effort} in the string values of extraBody. Without effort, a value that is only ${effort} removes its key.
static void SubstituteEffort (json& j, const std::string& effort) {
const std::string var = "${effort}";
if (j.is_object()) {
for (auto it = j.begin(); it!=j.end(); ) {
if (effort.empty() && it->is_string() && it->get<std::string>()==var) it = j.erase(it);
else SubstituteEffort(*it++, effort);
}}
else if (j.is_array()) for (auto& item: j) SubstituteEffort(item, effort);
else if (j.is_string()) {
auto& s = j.get_ref<std::string&>();
for (size_t pos = s.find(var); pos!=std::string::npos; pos = s.find(var, pos + effort.size())) s.replace(pos, var.size(), effort);
}}

static bool HasEffortVariable (const json& j) {
if (j.is_string()) return j.get_ref<const std::string&>().find("${effort}")!=std::string::npos;
if (j.is_object() || j.is_array()) for (auto& item: j) if (HasEffortVariable(item)) return true;
return false;
}

std::vector<std::string> AgentSession::GetEffortLevels () const {
auto list = AgentModels::GetKnown(config.url);
const AgentModel* m = list? list->Find(model) : nullptr;
if (m && m->announced) return m->efforts;
// The server tells nothing: the configuration has to tell how to send the level
if (HasEffortVariable(config.extraBody)) return AGENT_EFFORT_LEVELS;
return {};
}

std::string AgentSession::GetActiveEffort () const {
if (effort.empty()) return effort;
auto levels = GetEffortLevels();
return std::find(levels.begin(), levels.end(), effort)!=levels.end()? effort : std::string();
}

// Text of the reasoning of a message, empty if there is none or if it is encrypted
static std::string ExtractReasoning (const json& message) {
for (auto key: { "reasoning", "reasoning_content" }) {
auto it = message.find(key);
if (it!=message.end() && it->is_string() && !trim_copy(it->get<std::string>()).empty()) return trim_copy(it->get<std::string>());
}
std::string text;
auto details = message.find("reasoning_details");
if (details!=message.end() && details->is_array()) for (auto& item: *details) {
if (!item.is_object()) continue;
for (auto key: { "text", "summary" }) {
auto it = item.find(key);
if (it==item.end() || !it->is_string()) continue;
std::string part = trim_copy(it->get<std::string>());
if (!part.empty()) text += (text.empty()? "" : "\n\n") + part;
break;
}}
return text;
}

// The assistant message as returned by the model, so that its additional fields (reasoning, reasoning_details, signatures...)
// are sent back unchanged in the next requests. Null fields are removed, and content is always a string.
static json MakeAssistantMessage (json message) {
for (auto it = message.begin(); it!=message.end(); ) {
if (it->is_null()) it = message.erase(it);
else ++it;
}
message["role"] = "assistant";
if (!message.contains("content") || !message["content"].is_string()) message["content"] = "";
return message;
}

json AgentSession::BuildRequestBody () {
json body = json::object();
json extra = config.extraBody;
std::string level = GetActiveEffort();
if (HasEffortVariable(extra)) SubstituteEffort(extra, level);
else if (!level.empty()) {
// Format of OpenRouter, added to the other settings of extraBody if any
if (!extra.contains("reasoning") || !extra["reasoning"].is_object()) extra["reasoning"] = json::object();
extra["reasoning"]["effort"] = level;
}
for (auto& [key, value]: extra.items()) body[key] = value;
if (!model.empty()) body["model"] = model;
json tools = AgentTools::GetDefinitions(config);
const std::string& systemPrompt = GetSystemPrompt();
if (!tools.empty()) body["tools"] = tools;
json msgs = json::array();
if (!systemPrompt.empty()) msgs.push_back({ {"role", "system"}, {"content", systemPrompt} });
for (auto& m: messages) {
msgs.push_back(m);
if (m.contains("content") && m["content"].is_array()) msgs.back()["content"] = SimplifyContent(m["content"]);
}
body["messages"] = msgs;
if (config.temperature>=0) body["temperature"] = config.temperature;
if (config.maxTokens>0) body["max_tokens"] = config.maxTokens;
body["stream"] = config.stream;
if (config.stream) {
// Otherwise, most servers don't count the tokens. null in extraBody: for a server which refuses this parameter.
if (!body.contains("stream_options")) body["stream_options"] = { {"include_usage", true} };
else if (body["stream_options"].is_null()) body.erase("stream_options");
}
else body.erase("stream_options");
return body;
}

const std::string& AgentSession::GetSystemPrompt () {
if (!systemPromptFrozen) {
systemPrompt = BuildSystemPrompt(!AgentTools::GetDefinitions(config).empty());
systemPromptFrozen = true;
}
return systemPrompt;
}

// Content of a file of contextFiles, or empty if it doesn't exist or can't be read
static std::string ReadContextFile (const std::string& name, const wxString& root, size_t maxChars) {
wxFileName fn(U(name));
if (!fn.IsAbsolute()) fn.MakeAbsolute(root);
fn.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
wxString text;
if (!ReadWorkspaceTextFile(fn.GetFullPath(), text)) return std::string();
text.Replace("\r\n", "\n");
std::string content = U(text);
if (content.size()>maxChars) {
size_t cut = maxChars;
while (cut>0 && (static_cast<unsigned char>(content[cut]) & 0xC0)==0x80) cut--;
content = content.substr(0, cut) + format("\n[Truncated: the file is longer than {} bytes.]", maxChars);
}
while (!content.empty() && (content.back()=='\n' || content.back()=='\r')) content.pop_back();
return content;
}

std::string AgentSession::BuildSystemPrompt (bool hasTools) {
std::string systemPrompt = AgentConfig::ExpandConversationVariables(config.systemPrompt, root);
if (hasTools) {
if (!systemPrompt.empty()) systemPrompt += "\n\n";
systemPrompt += format("The workspace root is the folder '{}'. All file paths are relative to it and use '/' as separator.", U(GetWorkspaceName(root)));
// Places outside the workspace the agent may use without asking, resolved as absolute paths
ToolContext paths(root, config.limits);
paths.SetAllowedPaths(config.readablePaths, config.writablePaths);
std::string outside;
for (auto& p: paths.readablePaths) outside += (outside.empty()? "" : ", ") + U(p.path) + " (read only)";
for (auto& p: paths.writablePaths) outside += (outside.empty()? "" : ", ") + U(p.path);
if (!outside.empty()) systemPrompt += " Outside of the workspace, you can also access these files and directories, with absolute paths: " + outside + ".";
if (AgentTools::IsEnabled("get_editor_context", config)) systemPrompt += " The user works in a text editor: when they refer to the current file, the selection, the cursor or 'here', call get_editor_context.";
}
// Instruction files of the project (AGENTS.md...), when they exist
for (auto& name: config.contextFiles) {
std::string content = ReadContextFile(name, root, config.limits.contextFileMaxChars);
if (content.empty()) continue;
if (!systemPrompt.empty()) systemPrompt += "\n\n";
systemPrompt += format("Contents of {}:\n\n{}", name, content);
}
return systemPrompt;
}

bool AgentSession::SendChatRequest () {
if (busy) return false;
std::string body = BuildRequestBody().dump();
auto response = std::make_shared<ChatStream>();
std::weak_ptr<bool> weakAlive = alive;
auto onEnd = [this, weakAlive, response](const std::string& error){
auto lock = weakAlive.lock();
if (!lock || !*lock) return;
busy = false;
request = wxWebRequest();
connection = nullptr;
response->Finish();
// More precise than the error of the connection
OnChatResponse(*response, response->GetError().empty()? error : response->GetError());
};
if (config.stream) {
connection = StartAgentStream(config, "chat/completions", body, [this, weakAlive, response](const std::string& data){
auto lock = weakAlive.lock();
if (!lock || !*lock) return;
size_t before = response->GetContent().size();
response->Append(data.data(), data.size());
if (response->GetContent().size()!=before && pendingTextCallback) pendingTextCallback(response->GetContent(), false);
}, onEnd);
if (!connection) return false;
}
else {
request = CreateAgentRequest(config, "chat/completions", body);
if (!request.IsOk()) return false;
WebRequester::Get().Send(request, [response, onEnd](const wxWebRequestEvent& e){
std::string body, error;
ReadAgentResponse(e, body, error);
response->Append(body.data(), body.size());
onEnd(error);
});
}
busy = true;
stream = response;
return true;
}

bool AgentSession::Send (const wxString& prompt, const AgentAttachments& attachments, const ResponseCallback& callback, const ToolCallCallback& toolCallback, const TextCallback& textCallback) {
if (IsBusy()) return false;
cancelled = std::make_shared<std::atomic<bool>>(false);
exchangeStart = messages.size();
toolIterations = 0;
usage = TokenUsage();
reasoning.clear();
pendingCallback = callback;
pendingToolCallback = toolCallback;
pendingTextCallback = textCallback;
stream = nullptr;
messages.push_back({ {"role", "user"}, {"content", MakeMessageContent(U(prompt), attachments)} });
bool started = SendChatRequest();
if (!started) messages.erase(messages.begin() +exchangeStart, messages.end());
return started;
}

void AgentSession::FailExchange (const std::string& error) {
// Remove the unanswered exchange so that the history stays consistent
if (exchangeStart<messages.size()) messages.erase(messages.begin() +exchangeStart, messages.end());
pendingCallback(false, U(error));
}

void AgentSession::OnChatResponse (const ChatStream& response, std::string error) {
if (error.empty() && response.IsInterrupted()) error = GetTranslation("AgentAnswerInterrupted");
if (error.empty()) try {
json j = response.GetResponse();
// Tokens are counted in the conversation total even if the exchange fails later
json u = j.contains("usage")? j["usage"] : json();
usage.Add(u);
totalUsage.Add(u);
auto& message = j.at("choices").at(0).at("message");
std::string step = ExtractReasoning(message);
if (!step.empty()) reasoning += (reasoning.empty()? "" : "\n\n") + step;
std::string content = message.contains("content") && message["content"].is_string()? message["content"].get<std::string>() : "";
auto toolCalls = message.find("tool_calls");
if (toolCalls!=message.end() && toolCalls->is_array() && !toolCalls->empty()) {
stream = nullptr;
if (!trim_copy(content).empty() && pendingTextCallback) pendingTextCallback(content, true);
HandleToolCalls(message);
return;
}
if (!content.empty()) {
messages.push_back(MakeAssistantMessage(message));
pendingCallback(true, U(content));
return;
}
error = GetTranslation("AgentEmptyResponse");
} catch (std::exception& ex) {
error = format("{}: {}", GetTranslation("AgentInvalidResponse"), ex.what());
}
FailExchange(error);
}

// "Always allow" in a tool confirmation: the grant is written in the entry of the agent in agents.json
// (the grant for the current session is recorded by ToolContext::Ask)
static void SavePermanentGrant (const std::string& agentName, const ConfirmRequest& request) {
using ordered_json = nlohmann::ordered_json;
std::string value = U(wxString(request.grantValue).Trim(true).Trim(false));
if (value.empty() || request.grant==GrantKind::None) return;
auto appendUnique = [&](ordered_json& agent, const std::string& key){
if (!agent.contains(key) || !agent[key].is_array()) agent[key] = ordered_json::array();
auto& list = agent[key];
if (std::find(list.begin(), list.end(), ordered_json(value))==list.end()) list.push_back(value);
};
// tools: an array becomes an object; without tools in the agent, those of defaults must still apply
auto allowTool = [&](ordered_json& agent, const ordered_json& defaults){
auto toObject = [](const ordered_json& names){
ordered_json o = ordered_json::object();
for (auto& n: names) if (n.is_string()) o[n.get<std::string>()] = "default";
return o;
};
if (agent.contains("tools")) {
auto& t = agent["tools"];
if (t.is_array()) t = toObject(t);
t[value] = "allow";
}
else if (defaults.contains("tools") && defaults["tools"].is_array()) {
agent["tools"] = toObject(defaults["tools"]);
agent["tools"][value] = "allow";
}
else if (defaults.contains("tools") && defaults["tools"].is_object()) agent["tools"] = ordered_json { {value, "allow"} };
else agent["tools"] = ordered_json { {"*", "default"}, {value, "allow"} };
};
wxString error;
bool ok = AgentConfig::UpdateEntry(agentName, [&](ordered_json& agent, const ordered_json& defaults){
switch(request.grant){
case GrantKind::Tool: allowTool(agent, defaults); break;
case GrantKind::Command: appendUnique(agent, "allowedCommands"); break;
case GrantKind::ReadPath: appendUnique(agent, "readablePaths"); break;
case GrantKind::WritePath: appendUnique(agent, "writablePaths"); break;
default: break;
}}, error);
if (!ok) wxMessageBox(error, MSG("Error"), wxICON_ERROR | wxOK);
}

void AgentSession::HandleToolCalls (json message) {
if (++toolIterations > config.maxToolIterations) {
FailExchange(format(GetTranslation("AgentTooManyToolCalls"), config.maxToolIterations));
return;
}
json calls = message["tool_calls"];
for (size_t i=0; i<calls.size(); i++) {
if (!calls[i].contains("id") || !calls[i]["id"].is_string()) calls[i]["id"] = format("call_{}_{}", toolIterations, i);
}
message["tool_calls"] = calls;
messages.push_back(MakeAssistantMessage(message));
ToolContext context(root, config.limits);
// Called on the main thread: the dialog may have been closed, or the conversation cleared, in the meantime
std::weak_ptr<bool> confirmAlive = alive;
auto confirm = confirmCallback;
std::string agentName = config.name;
if (confirm) context.confirm = [confirmAlive, confirm, agentName](ConfirmRequest& request){
auto lock = confirmAlive.lock();
if (!lock || !*lock) return ToolConfirmation::Stop;
auto answer = confirm(request);
if (answer==ToolConfirmation::AllowAlways) SavePermanentGrant(agentName, request);
return answer;
};
context.grants = grants;
context.shell = config.shell;
context.allowedCommands = config.allowedCommands;
context.SetAllowedPaths(config.readablePaths, config.writablePaths);
context.conversationsDir = GetConversationsDir(config, root);
context.cancelled = cancelled;
context.luaEnv = luaEnv;
// Tools and permissions are found here, on the main thread, from the configuration; null tool: unknown tool.
// The thread keeps its own reference to each tool, even if a script replaces or removes it meanwhile.
std::vector<AgentToolPtr> tools;
std::vector<ToolPermission> permissions;
for (auto& call: calls) {
std::string name = call.contains("function") && call["function"].is_object()? call["function"].value("name", "") : "";
auto tool = AgentTools::Find(name);
tools.push_back(tool);
permissions.push_back(tool? AgentTools::GetPermission(*tool, config) : ToolPermission::Deny);
}
// Tools run in their own thread, so that the interface stays responsive during long commands or searches.
// Results come back to the main thread with CallAfter, only if the session still exists.
toolsRunning = true;
std::weak_ptr<bool> weakAlive = alive;
std::thread([this, weakAlive, calls, tools, permissions, context](){
std::vector<ToolResult> results;
bool stopped = false;
for (size_t i=0; i<calls.size() && !context.IsCancelled(); i++) {
auto& call = calls[i];
std::string name, arguments;
if (call.contains("function") && call["function"].is_object()) {
auto& function = call["function"];
name = function.value("name", "");
if (function.contains("arguments")) {
auto& a = function["arguments"];
arguments = a.is_string()? a.get<std::string>() : a.dump();
}}
// The model may call a tool that wasn't offered to it: Execute never runs a denied tool
ToolResult result = tools[i]? AgentTools::Execute(*tools[i], arguments, context, permissions[i]) : ToolResult::Error(format("Unknown tool: {}. Only use the tools you were given.", name));
results.push_back(result);
json args;
try { args = json::parse(arguments); } catch (...) { args = arguments; }
wxGetApp().CallAfter([this, weakAlive, name, args, result](){
auto lock = weakAlive.lock();
if (lock && *lock && pendingToolCallback) pendingToolCallback(name, args, result);
});
if (result.stop) {
stopped = true;
break;
}}
wxGetApp().CallAfter([this, weakAlive, calls, results, stopped](){
auto lock = weakAlive.lock();
if (lock && *lock) OnToolCallsDone(calls, results, stopped);
});
}).detach();
}

void AgentSession::OnToolCallsDone (const json& calls, const std::vector<ToolResult>& results, bool stopped) {
toolsRunning = false;
if (*cancelled) {
FailExchange(GetTranslation("AgentRequestCancelled"));
return;
}
if (stopped) {
// Remaining tool calls are abandoned along with the whole exchange
FailExchange(GetTranslation("AgentStoppedByUser"));
return;
}
for (size_t i=0; i<results.size(); i++) {
std::string name = calls[i].contains("function") && calls[i]["function"].is_object()? calls[i]["function"].value("name", "") : "";
messages.push_back({ {"role", "tool"}, {"tool_call_id", calls[i]["id"]}, {"name", name}, {"content", results[i].text} });
}
if (!SendChatRequest()) FailExchange(GetTranslation("AgentSendFailed"));
}

void AgentSession::ListModels (const ModelListCallback& callback, bool forceRefresh) {
auto list = AgentModels::GetKnown(config.url);
if (!forceRefresh && list && list->IsFresh(config.modelCacheHours)) {
callback(list, wxEmptyString);
return;
}
listing = callback;
int id = ++listingId;
std::weak_ptr<bool> weakAlive = alive;
AgentModels::Fetch(config, [this, weakAlive, id, forceRefresh](const AgentModelListPtr& list, const wxString& error){
auto lock = weakAlive.lock();
// Cancelled in the meantime
if (!lock || !*lock || !listing || id!=listingId) return;
auto callback = std::move(listing);
listing = nullptr;
// An old list is better than nothing, unless a new one was explicitly asked
auto old = list || forceRefresh? nullptr : AgentModels::GetKnown(config.url);
if (old) println("Unable to refresh the list of models: {}", U(error));
callback(list? list : old, error);
});
}

void AgentSession::UpdateModels () {
auto list = AgentModels::GetKnown(config.url);
if (list && list->IsFresh(config.modelCacheHours)) return;
AgentModels::Fetch(config, [](const AgentModelListPtr& list, const wxString& error){
if (!list) println("Unable to get the list of models: {}", U(error));
});
}
