#ifndef _____AGENT_CONVERSATION_HPP
#define _____AGENT_CONVERSATION_HPP
#include "../common/wxUtils.hpp"
#include "nlohmann/json.hpp"
#include <wx/datetime.h>
#include<vector>

// Extension of saved conversations; the only place where it is defined
#define AGENT_CONVERSATION_EXT ".chat.json"
#define AGENT_CONVERSATION_FORMAT "ngpad-agent-conversation"
#define AGENT_CONVERSATION_VERSION 1
#define AGENT_CONVERSATIONS_DEFAULT_DIR "conversations"

struct AgentConfig;

// Metadata of a saved conversation
struct ConversationInfo {
wxString title; // Custom title, empty if none
wxString preview; // Beginning of the first message
wxString agent;
wxString root; // Absolute, as saved; see GetConversationRoot
wxString rootRelative; // From the directory of the file to the root, with '/'; empty if the file isn't under the root
bool old = false; // Written before preview and rootRelative existed
wxDateTime date; // Last message; if unknown, modification date of the file, only set by ReadConversationInfo

static ConversationInfo FromJson (const nlohmann::json& data);
};

// Filter for file dialogs, built from AGENT_CONVERSATION_EXT
wxString GetConversationFileFilter ();
// Add the extension if the path doesn't already end with it
wxString AddConversationExtension (const wxString& path);
bool HasConversationExtension (const wxString& path);

// Directory of automatically saved conversations: conversationsDir of the agent, relative to the workspace root,
// or by default the conversations directory next to the config directory containing agents.json
wxString GetConversationsDir (const AgentConfig& config, const wxString& root);
// New file name for an automatically saved conversation: date, time and workspace name
wxString MakeAutoConversationPath (const wxString& dir, const wxString& root);

// Path from the directory of a conversation file to the root, with '/' ("." if it is the same directory); empty if the file isn't under the root
wxString GetRootRelative (const wxString& path, const wxString& root);
// Root of a saved conversation: rootRelative if this directory exists, so that a project can be moved or copied, otherwise the saved root, which may no longer exist.
// Old files have no rootRelative: those in the conversations directory of the project windowRoot (conversationsDir of one of the agents) belong to this project.
wxString GetConversationRoot (const ConversationInfo& info, const wxString& path, const wxString& windowRoot, const std::vector<AgentConfig>& configs);
// Beginning of the first message of the user, on a single line
std::string MakeConversationPreview (const nlohmann::json& messages);

// Read only the metadata of a conversation, at the beginning of the file; old files without preview or lastMessage are read entirely.
// The result is kept in memory until the date of the file changes. An unreadable file is only reported on the console. Main thread only.
bool ReadConversationInfo (const wxString& path, ConversationInfo& info);
// Read and check a conversation file (format and version)
bool ReadConversationFile (const wxString& path, nlohmann::json& data, wxString& error);
// Change the title of a conversation which isn't open in a window. Neither the other values nor the date of the last message change.
bool RenameConversationFile (const wxString& path, const wxString& title, wxString& error);
// Write through a temporary file, so that a crash never leaves a truncated file. Missing directories are created.
bool WriteConversationFile (const wxString& path, const nlohmann::ordered_json& data, wxString& error);

#endif
