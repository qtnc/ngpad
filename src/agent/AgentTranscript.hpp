#ifndef _____AGENT_TRANSCRIPT_HPP
#define _____AGENT_TRANSCRIPT_HPP
#include "../common/wxUtils.hpp"
#include "nlohmann/json.hpp"
#include<vector>

// Display journal of a conversation: what is shown in the window, saved with the conversation to show it identically when it is opened again.
// Each entry is {"kind": "prompt"|"answer"|"error"|"info"|"tool", "text": ..., "stats": ...}, and is designated by its number.
// Knows nothing about how the entries are displayed.
class AgentTranscript {
private:
nlohmann::json entries = nlohmann::json::array();
std::vector<size_t> exchangeStarts; // Prompt of each successful exchange
size_t pendingStart = NONE; // Prompt of the exchange in progress

size_t FindLastPrompt () const;

public:
static constexpr size_t NONE = static_cast<size_t>(-1);

const nlohmann::json& GetEntries () const { return entries; }
// Without the exchange in progress
nlohmann::json GetCompletedEntries () const;
// Return the new entry; the reference is valid until the next modification
const nlohmann::json& Add (const std::string& kind, const wxString& text, const wxString& stats = wxEmptyString);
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
