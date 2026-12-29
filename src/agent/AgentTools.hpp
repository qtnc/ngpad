#ifndef _____AGENT_TOOLS_HPP
#define _____AGENT_TOOLS_HPP
#include "AgentConfig.hpp"
#include<atomic>
#include<functional>
#include<memory>
#include<mutex>
#include<set>
#include<vector>

// AllowSession and AllowAlways are only returned by the confirmation callback: ToolContext records the grant and returns Allow to the tools
enum class ToolConfirmation { Allow, AllowSession, AllowAlways, Deny, Stop };

// What "allow for the session" and "always allow" apply to in a confirmation. None: the action can only be allowed once
enum class GrantKind { None, Tool, Command, ReadPath, WritePath };

struct ConfirmRequest {
wxString message, details; // details: long text (command, script...) shown in a read-only text field
bool denyByDefault = false;
GrantKind grant = GrantKind::None;
wxString grantValue; // Tool name, command pattern or path (relative to the root, or absolute); the user can edit commands and paths
};

// How a tool uses a path, for paths outside the workspace root:
// RootOnly: never accepted outside the root, without asking (e.g. listing open documents);
// Read: accepted if covered by readablePaths or writablePaths, else the user is asked immediately;
// Write: accepted if covered by writablePaths, else accepted but the confirmation of the tool is always asked (outsideWorkspace).
enum class PathAccess { RootOnly, Read, Write };

// Entry of readablePaths / writablePaths: absolute, normalized with '/' and without trailing '/'
struct AllowedPath {
wxString path;
bool isPattern; // Contains wildcards: matched with MatchGlob; otherwise the file or directory and all its content
};

// Grants given by the user for the rest of the session, from confirmations. Shared between the session and the tool threads.
struct SessionGrants {
std::mutex mutex;
std::set<std::string> tools;
std::vector<std::string> commands;
std::vector<AllowedPath> readPaths, writePaths;
};

// Lua environment of an agent: globals defined by run_lua scripts persist in it during the conversation
struct LuaEnvironment {
int ref = -2; // LUA_NOREF until first use
~LuaEnvironment ();
};

// Tools are executed in a separate thread: the context is copied into it and must not refer to the session
struct ToolContext {
// Called on the main thread; may modify request.grantValue (edited by the user)
typedef std::function<ToolConfirmation(ConfirmRequest& request)> ConfirmCallback;
wxString root, rootDir; // rootDir: normalized, with trailing separator
AgentLimits limits;
std::string shell;
std::vector<std::string> allowedCommands;
std::vector<AllowedPath> readablePaths, writablePaths;
std::vector<wxString> ignoredDirs, excludedExtensions;
wxString conversationsDir; // Absolute directory of the saved conversations of the agent, see IsConversationPath
ConfirmCallback confirm;
ToolPermission permission = ToolPermission::Ask; // Effective permission of the tool being executed: Allow skips confirmations
std::shared_ptr<std::atomic<bool>> cancelled;
std::shared_ptr<LuaEnvironment> luaEnv;
std::shared_ptr<SessionGrants> grants;
// State of the tool call being executed (the context is copied for each call)
std::string toolName;
mutable bool outsideWorkspace = false; // A path to write is outside the workspace and not covered by writablePaths: always confirm
mutable wxString outsidePath; // The first such path
mutable bool stopped = false; // The user chose to stop the agent in a confirmation asked by ResolvePath
mutable std::vector<wxString> approvedReads; // Paths outside the workspace the user allowed to read during this call

ToolContext (const wxString& root, const AgentLimits& limits);
void SetAllowedPaths (const std::vector<std::string>& readable, const std::vector<std::string>& writable);
// Resolve a path given by the model (relative to the root, or absolute), and check it is accessible (see PathAccess)
bool ResolvePath (const std::string& input, wxString& absPath, std::string& error, PathAccess access) const;
bool IsInWorkspace (const wxString& absPath) const;
// Path shown to the model: relative to the root, or absolute outside of it; always with '/'
std::string GetRelativePath (const wxString& absPath, bool isDir = false) const;
bool IsIgnoredDir (const wxString& name) const;
bool IsExcludedFile (const wxString& name) const;
// Saved conversations are excluded from list_files, search_files and replace_in_files: their directory with all its content,
// or only the conversation files if this directory contains the workspace (e.g. "." in conversationsDir)
bool IsConversationPath (const wxString& absPath) const;
bool IsCancelled () const { return cancelled && *cancelled; }
// Ask the user on the main thread, unless the tool is allowed (by its permission or for the session). Returns Allow, Deny or Stop.
// grant: what the user can allow for the session; Tool means the current tool, and grantValue is then ignored.
ToolConfirmation Confirm (const wxString& message, bool denyByDefault = false, const wxString& details = wxEmptyString, GrantKind grant = GrantKind::Tool, const wxString& grantValue = wxEmptyString) const;
// Ask the user on the main thread, whatever the permission of the tool, and record a grant for the session if asked. Returns Allow, Deny or Stop.
ToolConfirmation Ask (ConfirmRequest& request) const;
// Whether a command matches allowedCommands or a command allowed for the session
bool IsCommandAllowed (const std::string& command) const;
private:
void AddGrant (const ConfirmRequest& request) const;
bool IsAllowedOutside (const wxString& absPath, PathAccess access) const;
};

struct ToolResult {
bool error;
std::string text;
bool stop = false; // The user asked to stop the agent

static ToolResult Ok (const std::string& text) { return { false, text }; }
static ToolResult Error (const std::string& text) { return { true, "Error: " + text }; }
static ToolResult Stop () { return { true, "Error: The user stopped the agent.", true }; }
};

struct AgentTool {
typedef std::function<ToolResult(const nlohmann::json& args, const ToolContext& context)> Handler;
std::string name, description;
nlohmann::json parameters;
Handler handler;
bool modifiesFiles = false;
bool mainThread = false; // The handler works mostly with documents and the GUI: run it entirely on the main thread
bool readOnly = false; // No side effect: allowed by default, and not affected by "*" in the tools setting
bool requiresExplicitAllow = false; // Can do anything (commands, Lua): allowed without confirmation only by "allow" on its own key, never by "*"
bool custom = false; // Defined by a script (app:addAgentTool), not built-in
};

typedef std::shared_ptr<const AgentTool> AgentToolPtr;

// Registry of the tools an agent can use. All functions can be called from any thread.
// Built-in tools are registered on first access; other tools (e.g. from Lua scripts) can be added with Register.
// Tools are immutable once registered: a tool being executed stays valid even if it is replaced or removed meanwhile.
class AgentTools {
public:
// Snapshot of the registered tools, in the order of registration
static std::vector<AgentToolPtr> GetAll ();
// Add a tool, or replace the tool with the same name
static void Register (const AgentTool& tool);
static bool Unregister (const std::string& name);
static AgentToolPtr Find (const std::string& name);
static nlohmann::json GetDefinitions (const AgentConfig& config);
// Effective permission of a tool for an agent: Allow, Ask or Deny (never Default). Deny means the tool isn't available at all
static ToolPermission GetPermission (const AgentTool& tool, const AgentConfig& config);
static bool IsEnabled (const std::string& name, const AgentConfig& config);
// permission: result of GetPermission
static ToolResult Execute (const AgentTool& tool, const std::string& arguments, const ToolContext& context, ToolPermission permission);
};

// Read a text file: the content of the editor if it is open, otherwise the file on disk with its encoding. False if it doesn't exist or is binary.
// Line ends are converted to LF. Can be called from any thread.
bool ReadWorkspaceTextFile (const wxString& filename, wxString& text);

// Valid UTF-8 from bytes in UTF-8 or else in the given encoding; CRLF are converted to LF
std::string ToValidUTF8 (const std::string& bytes, wxMBConv& fallback);

// Whether a command matches one of the glob patterns of allowedCommands (see doc/agents.md). Commands containing characters with a special meaning for shells never match.
bool IsAllowedCommand (const std::string& command, const std::vector<std::string>& patterns);
// Pattern proposed to allow a command for the session: the program, followed by the subcommand if there is one (e.g. "git diff")
std::string ProposeCommandPattern (const std::string& command);

ToolResult ToolRunCommand (const nlohmann::json& args, const ToolContext& context);
ToolResult ToolRunLua (const nlohmann::json& args, const ToolContext& context);

// Lua functions app:addAgentTool and app:removeAgentTool (AgentLua.cpp)
struct lua_State;
int LuaAddAgentTool (lua_State* L);
int LuaRemoveAgentTool (lua_State* L);

#endif
