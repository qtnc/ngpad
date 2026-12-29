#include "AgentTranscript.hpp"
#include "../common/stringUtils.hpp"

using json = nlohmann::json;

static bool IsKnownKind (const std::string& kind) {
return kind=="prompt" || kind=="answer" || kind=="error" || kind=="info" || kind=="tool";
}

size_t AgentTranscript::FindLastPrompt () const {
for (size_t i=entries.size(); i-->0; ) {
if (entries[i]["kind"]=="prompt") return i;
}
return 0;
}

json AgentTranscript::GetCompletedEntries () const {
if (pendingStart>=entries.size()) return entries;
return json(entries.begin(), entries.begin() +pendingStart);
}

const json& AgentTranscript::Add (const std::string& kind, const wxString& text, const wxString& stats) {
json entry = { {"kind", kind}, {"text", U(text)} };
if (!stats.empty()) entry["stats"] = U(stats);
entries.push_back(entry);
return entries.back();
}

void AgentTranscript::Clear () {
entries = json::array();
exchangeStarts.clear();
pendingStart = NONE;
}

void AgentTranscript::Restore (const json& saved) {
Clear();
if (!saved.is_array()) return;
for (auto& entry: saved) {
if (!entry.is_object()) continue;
std::string kind = entry.value("kind", "");
if (!IsKnownKind(kind)) continue;
// Only successful exchanges have an answer
if (kind=="answer") exchangeStarts.push_back(FindLastPrompt());
Add(kind, U(entry.value("text", "")), kind=="answer"? wxString(U(entry.value("stats", ""))) : wxString());
}}

void AgentTranscript::BeginExchange () {
pendingStart = FindLastPrompt();
}

void AgentTranscript::EndExchange (bool success) {
if (success && pendingStart!=NONE) exchangeStarts.push_back(pendingStart);
pendingStart = NONE;
}

size_t AgentTranscript::RemoveLastExchange () {
if (exchangeStarts.empty()) return entries.size();
size_t start = exchangeStarts.back();
exchangeStarts.pop_back();
if (start<entries.size()) entries.erase(entries.begin() +start, entries.end());
return start;
}
