#include "AgentTranscript.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include "../common/stringUtils.hpp"
#include <wx/datetime.h>

// Short date of the system
#define DEFAULT_DATE_FORMAT "%x %H:%M"

using json = nlohmann::json;

static bool IsKnownKind (const std::string& kind) {
return kind=="prompt" || AgentTranscript::IsWrittenByModel(kind) || kind=="error" || kind=="info" || kind=="tool";
}

bool AgentTranscript::IsWrittenByModel (const std::string& kind) {
return kind=="answer" || kind=="step" || kind=="partial";
}

wxDateTime AgentTranscript::ParseTime (const std::string& time) {
wxString text = U(time);
wxDateTime dt;
if (!text.EndsWith("Z", &text) || !dt.ParseISOCombined(text)) return wxInvalidDateTime;
return dt.FromUTC();
}

std::string AgentTranscript::TimeToString (const wxDateTime& date) {
return U(date.ToUTC().FormatISOCombined() + "Z");
}

wxString AgentTranscript::FormatDate (const wxDateTime& date, bool always) {
wxString format = U(wxGetApp().GetConfig().get("agent_date_format", DEFAULT_DATE_FORMAT));
if (format.empty() && always) format = DEFAULT_DATE_FORMAT;
return format.empty() || !date.IsValid()? wxString() : date.Format(format);
}

wxDateTime AgentTranscript::GetLastMessageTime (const json& entries) {
if (entries.is_array()) for (size_t i=entries.size(); i-->0; ) {
auto& entry = entries[i];
if (!entry.is_object() || !entry.contains("time") || !entry["time"].is_string()) continue;
std::string kind = entry.value("kind", "");
if (kind!="answer" && (kind!="prompt" || U(entry.value("text", "")).Trim(false).StartsWith("/"))) continue;
return ParseTime(entry["time"].get<std::string>());
}
return wxInvalidDateTime;
}

wxString AgentTranscript::GetTitle (const json& entry) {
std::string kind = entry.value("kind", "");
wxString title, time;
if (kind=="prompt") title = MSG("AgentPromptTitle");
else if (kind=="answer" || kind=="step") title = MSG("AgentAnswerTitle");
else if (kind=="partial") title = MSG("AgentPartialTitle");
else if (kind=="error") title = MSG("AgentErrorTitle");
else return wxEmptyString;
if (entry.contains("time") && entry["time"].is_string()) time = FormatDate(ParseTime(entry["time"].get<std::string>()));
return time.empty()? title : title + ", " + time;
}

wxString AgentTranscript::GetAttachmentLine (const json& entry) {
auto it = entry.find("attachments");
if (it==entry.end() || !it->is_array()) return wxEmptyString;
std::string names;
for (auto& name: *it) if (name.is_string()) names += (names.empty()? "" : ", ") + name.get<std::string>();
return names.empty()? wxString() : wxString(U(format(GetTranslation("AgentAttachments"), names)));
}

wxString AgentTranscript::ToText (bool markdown) const {
wxString out;
for (auto& entry: entries) {
wxString title = GetTitle(entry), stats = U(entry.value("stats", "")), attachments = GetAttachmentLine(entry);
if (!title.empty()) out << (markdown? "## " : "") << title << (markdown? "\n\n" : ":\n");
out << U(trim_copy(entry.value("text", ""))) << "\n\n";
if (!attachments.empty()) out << attachments << "\n\n";
if (!stats.empty()) out << stats << "\n\n";
}
return out;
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

const json& AgentTranscript::Add (const std::string& kind, const wxString& text, const wxString& stats, const std::string& reasoning, const json& attachments) {
json entry = { {"kind", kind}, {"text", U(text)}, {"time", TimeToString(wxDateTime::Now())} };
if (!stats.empty()) entry["stats"] = U(stats);
if (!reasoning.empty()) entry["reasoning"] = reasoning;
if (attachments.is_array() && !attachments.empty()) entry["attachments"] = attachments;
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
Add(kind, U(entry.value("text", "")), kind=="answer"? wxString(U(entry.value("stats", ""))) : wxString(), kind=="answer"? entry.value("reasoning", "") : "", kind=="prompt"? entry.value("attachments", json()) : json());
if (entry.contains("time")) entries.back()["time"] = entry["time"];
else entries.back().erase("time");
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
