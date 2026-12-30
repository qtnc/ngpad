#ifndef _____AGENT_TRANSCRIPT_HPP
#define _____AGENT_TRANSCRIPT_HPP
#include "../common/wxUtils.hpp"
#include "nlohmann/json.hpp"
#include <wx/datetime.h>
#include<vector>

// Display journal of a conversation: what is shown in the window, saved with the conversation to show it identically when it is opened again.
// Each entry is {"kind": "prompt"|"step"|"answer"|"partial"|"error"|"info"|"tool", "text": ..., "stats": ..., "reasoning": ..., "attachments": [...], "time": ...}, and is designated by its number.
// The time is in UTC, for example 2026-12-29T16:25:00Z. It is missing in old conversations.
// step: text written by the model before calling tools. partial: beginning of an answer which was cancelled or failed; the model doesn't know it.
// The reasoning is only the one of an answer; it is neither copied nor exported.
// The attachments are only the names of the files sent with a prompt.
// Knows nothing about the control which displays the entries.
class AgentTranscript {
private:
nlohmann::json entries = nlohmann::json::array();
std::vector<size_t> exchangeStarts; // Prompt of each successful exchange
size_t pendingStart = NONE; // Prompt of the exchange in progress

size_t FindLastPrompt () const;

public:
static constexpr size_t NONE = static_cast<size_t>(-1);

// Whether the text of an entry is Markdown written by the model
static bool IsWrittenByModel (const std::string& kind);
// Title of an entry, with its date if known (agent_date_format in config.ini); empty for outputs of commands and tool calls, which belong to the prompt before them
static wxString GetTitle (const nlohmann::json& entry);
// Time of an entry, or of the metadata of a conversation, from and to its saved form; invalid date if it can't be read
static wxDateTime ParseTime (const std::string& time);
static std::string TimeToString (const wxDateTime& date);
// With agent_date_format of config.ini; when it is empty, no date is shown unless always is true
static wxString FormatDate (const wxDateTime& date, bool always = false);
// Date of the last message sent or received, commands excluded; invalid if unknown
static wxDateTime GetLastMessageTime (const nlohmann::json& entries);
const nlohmann::json& GetEntries () const { return entries; }
// Line giving the names of the attachments of an entry, empty if there are none
static wxString GetAttachmentLine (const nlohmann::json& entry);
// Everything as Markdown, as written by the model, or as text, for an export
wxString ToText (bool markdown) const;
// Without the exchange in progress
nlohmann::json GetCompletedEntries () const;
// Return the new entry; the reference is valid until the next modification
const nlohmann::json& Add (const std::string& kind, const wxString& text, const wxString& stats = wxEmptyString, const std::string& reasoning = "", const nlohmann::json& attachments = nullptr);
void Clear ();
// Replace everything by a saved journal; unknown entries are ignored
void Restore (const nlohmann::json& saved);

// The exchange starts at the last prompt, which must already be in the journal
void BeginExchange ();
void EndExchange (bool success);
bool HasExchange () const { return !exchangeStarts.empty(); }
// Remove the last successful exchange and everything after it; return the number of the first removed entry
size_t RemoveLastExchange ();
};

#endif
