#include "AgentConversation.hpp"
#include "AgentConfig.hpp"
#include "AgentSession.hpp"
#include "AgentTranscript.hpp"
#include "AgentAttachment.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include <wx/filename.h>
#include <wx/datetime.h>
#include <wx/log.h>
#include<fstream>
#include<iterator>
#include<map>

using json = nlohmann::json;

#define PREVIEW_MAX_BYTES 200

wxString GetConversationFileFilter () {
return U(format(GetTranslation("AgentConversationFilter"), AGENT_CONVERSATION_EXT));
}

bool HasConversationExtension (const wxString& path) {
wxString ext = AGENT_CONVERSATION_EXT;
return path.Lower().EndsWith(ext.Lower());
}

wxString AddConversationExtension (const wxString& path) {
return HasConversationExtension(path)? path : path + AGENT_CONVERSATION_EXT;
}

wxString GetConversationsDir (const AgentConfig& config, const wxString& root) {
wxString dir = U(config.conversationsDir);
dir.Trim(true).Trim(false);
if (dir.empty()) {
// Next to the config directory where agents.json was found: user directory, or directory of the application
wxString base;
wxString configPath = wxGetApp().FindAppFile(AGENTS_CONFIG_FILENAME);
if (!configPath.empty()) base = wxFileName(configPath).GetPath(wxPATH_GET_VOLUME | wxPATH_NO_SEPARATOR);
if (!base.empty()) base = wxFileName(base).GetPath(wxPATH_GET_VOLUME | wxPATH_NO_SEPARATOR);
if (base.empty()) base = wxGetApp().GetUserDir();
return base + wxFILE_SEP_PATH + AGENT_CONVERSATIONS_DEFAULT_DIR;
}
// Relative paths, including ".", are relative to the workspace root
wxFileName fn = wxFileName::DirName(dir);
if (fn.IsRelative() && !root.empty()) fn.MakeAbsolute(root);
fn.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
return fn.GetPath(wxPATH_GET_VOLUME | wxPATH_NO_SEPARATOR);
}

wxString MakeAutoConversationPath (const wxString& dir, const wxString& root) {
wxString name = wxDateTime::Now().Format("%Y-%m-%d_%H-%M-%S");
wxString workspace = GetWorkspaceName(root);
for (auto c: wxString("\\/:*?\"<>|")) workspace.Replace(wxString(c), "_");
if (!workspace.empty()) name << "_" << workspace;
wxString path = dir + wxFILE_SEP_PATH + name + AGENT_CONVERSATION_EXT;
for (int i=2; wxFileExists(path); i++) path = dir + wxFILE_SEP_PATH + name + "-" + wxString::Format("%d", i) + AGENT_CONVERSATION_EXT;
return path;
}

static bool IsSameOrSubdir (const wxFileName& dir, const wxFileName& parent) {
if (!dir.GetVolume().IsSameAs(parent.GetVolume(), false) || dir.GetDirCount()<parent.GetDirCount()) return false;
for (size_t i=0; i<parent.GetDirCount(); i++) if (!dir.GetDirs()[i].IsSameAs(parent.GetDirs()[i], false)) return false;
return true;
}

static wxFileName NormalizeDir (const wxString& dir) {
wxFileName fn = wxFileName::DirName(dir);
fn.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
return fn;
}

wxString GetRootRelative (const wxString& path, const wxString& root) {
if (path.empty() || root.empty()) return wxEmptyString;
wxFileName dir = NormalizeDir(wxFileName(path).GetPath()), rootDir = NormalizeDir(root);
if (!IsSameOrSubdir(dir, rootDir)) return wxEmptyString;
wxString result;
for (size_t i=rootDir.GetDirCount(); i<dir.GetDirCount(); i++) result += result.empty()? ".." : "/..";
return result.empty()? wxString(".") : result;
}

wxString GetConversationRoot (const ConversationInfo& info, const wxString& path, const wxString& windowRoot, const std::vector<AgentConfig>& configs) {
wxString dir = NormalizeDir(wxFileName(path).GetPath()).GetPath(wxPATH_GET_VOLUME | wxPATH_NO_SEPARATOR);
if (!info.rootRelative.empty()) {
wxString root = NormalizeDir(dir + wxFILE_SEP_PATH + info.rootRelative).GetPath(wxPATH_GET_VOLUME | wxPATH_NO_SEPARATOR);
if (wxDirExists(root)) return root;
}
else if (info.old && !windowRoot.empty()) {
for (auto& config: configs) {
// Only a relative directory belongs to a project: the default directory and absolute ones contain the conversations of all projects
wxString configDir = U(config.conversationsDir);
configDir.Trim(true).Trim(false);
if (configDir.empty() || !wxFileName::DirName(configDir).IsRelative()) continue;
if (!dir.IsSameAs(GetConversationsDir(config, windowRoot), false) || GetRootRelative(path, windowRoot).empty()) continue;
return windowRoot;
}}
return info.root.empty()? info.root : wxFileName::DirName(info.root).GetPath(wxPATH_GET_VOLUME | wxPATH_NO_SEPARATOR);
}

std::string MakeConversationPreview (const json& messages) {
for (auto& m: messages) {
if (!m.is_object() || !m.contains("role") || m["role"]!="user") continue;
if (!m.contains("content")) return "";
std::string result;
bool space = false;
const std::string text = GetContentText(m["content"]);
for (char c: text) {
if (static_cast<unsigned char>(c)<=' ') {
space = !result.empty();
continue;
}
if (space) result += ' ';
space = false;
result += c;
if (result.size()>PREVIEW_MAX_BYTES) {
// Never cut in the middle of a character
size_t cut = PREVIEW_MAX_BYTES;
while (cut>0 && (static_cast<unsigned char>(result[cut]) & 0xC0)==0x80) cut--;
return result.substr(0, cut) + "\u2026";
}}
return result;
}
return "";
}

static wxString GetString (const json& data, const char* key) {
auto it = data.find(key);
return it!=data.end() && it->is_string()? U(it->get<std::string>()) : wxString();
}

ConversationInfo ConversationInfo::FromJson (const json& data) {
ConversationInfo info;
info.title = GetString(data, "title");
info.agent = GetString(data, "agent");
info.root = GetString(data, "root");
info.rootRelative = GetString(data, "rootRelative");
info.old = !data.contains("preview");
if (!info.old) info.preview = GetString(data, "preview");
else if (data.contains("messages")) info.preview = U(MakeConversationPreview(data["messages"]));
info.date = AgentTranscript::ParseTime(U(GetString(data, "lastMessage")));
if (!info.date.IsValid() && data.contains("transcript")) info.date = AgentTranscript::GetLastMessageTime(data["transcript"]);
return info;
}

static void CheckConversationFormat (const json& data) {
if (!data.is_object() || GetString(data, "format")!=AGENT_CONVERSATION_FORMAT) throw std::runtime_error(GetTranslation("AgentConversationNotConversation"));
int version = data.contains("version") && data["version"].is_number_integer()? data["version"].get<int>() : 0;
if (version<1 || version>AGENT_CONVERSATION_VERSION) throw std::runtime_error(format(GetTranslation("AgentConversationBadVersion"), version));
}

// Collects the simple values at the beginning of a conversation file, and stops before the first big one: system prompt, object or array
struct MetadataReader: json::json_sax_t {
json data = json::object();
std::string currentKey, error;
bool started = false;

bool Add (const json& value) {
if (!started) return false;
data[currentKey] = value;
return true;
}
bool null () override { return Add(nullptr); }
bool boolean (bool value) override { return Add(value); }
bool number_integer (number_integer_t value) override { return Add(value); }
bool number_unsigned (number_unsigned_t value) override { return Add(value); }
bool number_float (number_float_t value, const string_t&) override { return Add(value); }
bool string (string_t& value) override { return Add(value); }
bool binary (binary_t&) override { return false; }
bool start_object (std::size_t) override {
if (started) return false;
return started = true;
}
bool key (string_t& value) override {
currentKey = value;
return value!="systemPrompt";
}
bool end_object () override { return true; }
bool start_array (std::size_t) override { return false; }
bool end_array () override { return true; }
bool parse_error (std::size_t, const std::string&, const nlohmann::detail::exception& e) override {
error = e.what();
return false;
}
};

bool ReadConversationInfo (const wxString& path, ConversationInfo& info) {
struct CacheEntry { wxDateTime date; bool valid; ConversationInfo info; };
static std::map<wxString, CacheEntry> cache;
wxLogNull noLog;
wxDateTime date;
if (!wxFileExists(path) || !wxFileName(path).GetTimes(nullptr, &date, nullptr)) {
cache.erase(path);
return false;
}
auto it = cache.find(path);
if (it==cache.end() || it->second.date!=date) {
CacheEntry entry { date, false, {} };
try {
std::ifstream in(UFN(path), std::ios::binary);
// Not kept: the file may only be locked for a moment
if (!in) throw std::ios_base::failure("unable to open the file");
MetadataReader reader;
json::sax_parse(in, &reader);
if (!reader.error.empty()) throw std::runtime_error(reader.error);
// Old file, or keys in another order
if (reader.data.contains("preview") && reader.data.contains("version") && reader.data.contains("lastMessage")) CheckConversationFormat(reader.data);
else {
wxString error;
in.close();
if (!ReadConversationFile(path, reader.data, error)) throw std::runtime_error(U(error));
}
entry.info = ConversationInfo::FromJson(reader.data);
if (!entry.info.date.IsValid()) entry.info.date = date;
entry.valid = true;
} catch (std::ios_base::failure& e) {
println("Conversation ignored: {}: {}", U(path), e.what());
return false;
} catch (std::exception& e) {
println("Conversation ignored: {}: {}", U(path), e.what());
}
it = cache.insert_or_assign(path, entry).first;
}
if (it->second.valid) info = it->second.info;
return it->second.valid;
}

bool ReadConversationFile (const wxString& path, json& data, wxString& error) {
try {
std::ifstream in(UFN(path), std::ios::binary);
if (!in) throw std::runtime_error(GetTranslation("AgentConversationUnreadable"));
data = json::parse(in);
CheckConversationFormat(data);
if (!data.contains("messages") || !data["messages"].is_array()) throw std::runtime_error("\"messages\" must be an array");
for (auto& m: data["messages"]) if (!m.is_object() || !m.contains("role")) throw std::runtime_error("invalid item in \"messages\"");
} catch (std::exception& e) {
error = U(format(GetTranslation("AgentConversationLoadError"), U(path), e.what()));
return false;
}
return true;
}

bool RenameConversationFile (const wxString& path, const wxString& title, wxString& error) {
ConversationInfo info;
nlohmann::ordered_json data = nlohmann::ordered_json::object();
json checked;
if (!ReadConversationFile(path, checked, error)) return false;
try {
std::ifstream in(UFN(path), std::ios::binary);
auto saved = nlohmann::ordered_json::parse(in);
// Before the big values, for ReadConversationInfo. The order of the keys is kept.
data["title"] = U(title);
for (auto& [key, value]: saved.items()) if (key!="title") data[key] = value;
} catch (std::exception& e) {
error = U(format(GetTranslation("AgentConversationLoadError"), U(path), e.what()));
return false;
}
// The date of the file will no longer be the one of the conversation
if (!data.contains("lastMessage") && ReadConversationInfo(path, info)) data["lastMessage"] = AgentTranscript::TimeToString(info.date);
return WriteConversationFile(path, data, error);
}

bool WriteConversationFile (const wxString& path, const nlohmann::ordered_json& data, wxString& error) {
try {
wxFileName fn(path);
if (!fn.DirExists() && !fn.Mkdir(wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) throw std::runtime_error("unable to create the directory");
// Indented for readability; invalid UTF-8, which should never happen, is replaced instead of failing
std::string out = data.dump(1, '\t', false, nlohmann::ordered_json::error_handler_t::replace) + "\n";
wxString tmp = path + ".tmp";
{
std::ofstream o(UFN(tmp), std::ios::binary | std::ios::trunc);
o << out;
o.close();
if (!o) throw std::runtime_error("unable to write the file");
}
wxLogNull noLog;
if (!wxRenameFile(tmp, path, true)) {
wxRemoveFile(tmp);
throw std::runtime_error("unable to replace the file");
}
} catch (std::exception& e) {
error = U(format(GetTranslation("AgentConversationSaveError"), U(path), e.what()));
return false;
}
return true;
}
