#include "AgentModels.hpp"
#include "AgentRequest.hpp"
#include "AgentTranscript.hpp"
#include "../app/App.hpp"
#include "../app/WebRequester.hpp"
#include "../common/println.hpp"
#include "../common/stringUtils.hpp"
#include <wx/filename.h>
#include <wx/log.h>
#include<algorithm>
#include<fstream>
#include<unordered_map>

#define MODEL_CACHE_FILENAME "agent-models.json"
#define MODEL_CACHE_VERSION 1

using json = nlohmann::json;

static bool Contains (const json& list, const char* value) {
return std::find(list.begin(), list.end(), json(value))!=list.end();
}

static const json& GetMember (const json& j, const char* key) {
static const json none;
auto it = j.is_object()? j.find(key) : j.end();
return j.is_object() && it!=j.end()? *it : none;
}

AgentModel AgentModel::FromServer (const json& j) {
AgentModel m;
m.id = j.at("id").get<std::string>();
auto& architecture = GetMember(j, "architecture");
for (auto key: { "input_modalities", "output_modalities" }) {
auto& modalities = GetMember(architecture, key);
if (modalities.is_array() && !Contains(modalities, "text")) m.text = false;
}
auto &reasoning = GetMember(j, "reasoning"), &efforts = GetMember(reasoning, "supported_efforts"), &parameters = GetMember(j, "supported_parameters");
m.announced = reasoning.is_object() || parameters.is_array();
if (efforts.is_array()) for (auto& e: efforts) if (e.is_string()) m.efforts.push_back(e.get<std::string>());
if (m.efforts.empty() && parameters.is_array() && Contains(parameters, "reasoning_effort")) m.efforts = { "low", "medium", "high" };
// Servers give them in any order; unknown ones at the end
static const std::vector<std::string> levels = AGENT_EFFORT_LEVELS;
std::stable_sort(m.efforts.begin(), m.efforts.end(), [](const std::string& a, const std::string& b){
return std::find(levels.begin(), levels.end(), a) < std::find(levels.begin(), levels.end(), b);
});
return m;
}

AgentModel AgentModel::FromJson (const json& j) {
AgentModel m;
m.id = j.at("id").get<std::string>();
m.text = j.value("text", true);
m.announced = j.value("announced", false);
m.efforts = j.value("efforts", std::vector<std::string>());
return m;
}

json AgentModel::ToJson () const {
json j = { {"id", id}, {"announced", announced} };
if (!text) j["text"] = false;
if (!efforts.empty()) j["efforts"] = efforts;
return j;
}

const AgentModel* AgentModelList::Find (const std::string& id) const {
for (auto& m: models) if (m.id==id) return &m;
for (auto& m: models) if (iequals(m.id, id)) return &m;
return nullptr;
}

static bool CompareNames (const std::string& a, const std::string& b) {
int result = U(a).CmpNoCase(U(b));
return result? result<0 : a<b;
}

std::vector<std::string> AgentModelList::GetNames (const std::string& current) const {
auto currentModel = Find(current);
std::vector<std::string> names;
for (auto& m: models) if (m.text || &m==currentModel) names.push_back(m.id);
// Unknown to the server, but it is the one of the configuration or of the conversation
if (!currentModel && !current.empty() && !names.empty()) names.insert(std::upper_bound(names.begin(), names.end(), current, CompareNames), current);
return names;
}

bool AgentModelList::IsFresh (double hours) const {
if (!date.IsValid() || hours<=0) return false;
double age = (wxDateTime::Now() - date).GetSeconds().ToDouble();
// In the future: the clock was changed
return age>=0 && age < hours * 3600;
}

static std::unordered_map<std::string, AgentModelListPtr> known;
static std::unordered_map<std::string, std::vector<AgentModels::Callback>> pending; // By URL, so that several windows make a single request

static wxString GetCachePath () {
return wxFileName(wxGetApp().GetUserLocalDir(), MODEL_CACHE_FILENAME).GetFullPath();
}

// Always an object with the expected version and lists; empty if the file doesn't exist or can't be used
static json ReadCacheFile () {
std::ifstream in(UFN(GetCachePath()), std::ios::binary);
json j;
if (in) j = json::parse(in, nullptr, false);
if (GetMember(j, "version")!=json(MODEL_CACHE_VERSION) || !GetMember(j, "lists").is_object()) j = { {"version", MODEL_CACHE_VERSION}, {"lists", json::object()} };
return j;
}

static void SaveList (const std::string& url, const AgentModelList& list) {
// A URL can contain a password or a key, which must not be written there
if (url.find_first_of("@?")!=std::string::npos) return;
json models = json::array();
for (auto& m: list.models) models.push_back(m.ToJson());
// Read again: another instance may have written other lists
json j = ReadCacheFile();
j["lists"][url] = { {"date", AgentTranscript::TimeToString(list.date)}, {"models", models} };
wxString path = GetCachePath(), tmp = path + ".tmp";
{
std::ofstream out(UFN(tmp), std::ios::binary | std::ios::trunc);
out << j.dump(-1, ' ', false, json::error_handler_t::replace);
out.close();
if (!out) {
println("Unable to write {}", U(tmp));
return;
}}
wxLogNull noLog;
if (!wxRenameFile(tmp, path, true)) println("Unable to write {}", U(path));
}

AgentModelListPtr AgentModels::GetKnown (const std::string& url) {
static bool loaded = false;
if (!loaded) {
loaded = true;
json cache = ReadCacheFile();
for (auto& [listUrl, saved]: cache["lists"].items()) try {
auto list = std::make_shared<AgentModelList>();
list->date = AgentTranscript::ParseTime(saved.at("date").get<std::string>());
for (auto& m: saved.at("models")) list->models.push_back(AgentModel::FromJson(m));
known.emplace(listUrl, list);
} catch (std::exception& e) {
println("Model list ignored: {}: {}", listUrl, e.what());
}}
auto it = known.find(url);
return it==known.end()? nullptr : it->second;
}

static void OnFetched (const std::string& url, const std::string& body, std::string error) {
std::shared_ptr<AgentModelList> list;
if (error.empty()) try {
json j = json::parse(body);
list = std::make_shared<AgentModelList>();
for (auto& m: j.at("data")) if (GetMember(m, "id").is_string()) list->models.push_back(AgentModel::FromServer(m));
std::sort(list->models.begin(), list->models.end(), [](const AgentModel& a, const AgentModel& b){ return CompareNames(a.id, b.id); });
list->date = wxDateTime::Now();
AgentModels::GetKnown(url); // The file must have been read before, as it would replace nothing afterwards
known[url] = list;
SaveList(url, *list);
} catch (std::exception& e) {
list = nullptr;
error = format("{}: {}", GetTranslation("AgentInvalidResponse"), e.what());
}
auto callbacks = std::move(pending[url]);
pending.erase(url);
// Each one from the event loop: one of them can show a dialog
for (auto& callback: callbacks) wxGetApp().CallAfter([callback, list, error](){ callback(list, U(error)); });
}

void AgentModels::Fetch (const AgentConfig& config, const Callback& callback) {
std::string url = config.url;
auto& callbacks = pending[url];
callbacks.push_back(callback);
if (callbacks.size()>1) return;
wxWebRequest request = CreateAgentRequest(config, "models");
if (!request.IsOk()) {
OnFetched(url, "", GetTranslation("AgentSendFailed"));
return;
}
WebRequester::Get().Send(request, [url](const wxWebRequestEvent& e){
std::string body, error;
ReadAgentResponse(e, body, error);
OnFetched(url, body, error);
});
}
