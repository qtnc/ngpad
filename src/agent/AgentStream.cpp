#include "AgentStream.hpp"
#include<cstring>

using json = nlohmann::json;

// Strings received in one piece, or repeated in each piece
static bool IsWholeString (const std::string& key) {
return key=="id" || key=="type" || key=="role" || key=="format";
}

static std::string GetText (const json& obj, const char* key) {
auto it = obj.find(key);
return it!=obj.end() && it->is_string()? it->get<std::string>() : std::string();
}

// Item of the list which the piece continues, null if it is a new one
static json* FindItem (json& list, const json& piece) {
std::string id = GetText(piece, "id"), type = GetText(piece, "type");
bool hasIndex = piece.contains("index");
// Without any mark, a tool call can only be the continuation of the last one
if (!hasIndex && id.empty()) return piece.contains("function") && GetText(piece["function"], "name").empty() && !list.empty()? &list.back() : nullptr;
// From the end, as some servers give the same index to several calls
for (size_t i=list.size(); i-->0; ) {
auto& item = list[i];
if (!item.is_object() || (hasIndex && (!item.contains("index") || item["index"]!=piece["index"]))) continue;
std::string itemId = GetText(item, "id"), itemType = GetText(item, "type");
if (!hasIndex && itemId!=id) continue;
if (!id.empty() && !itemId.empty() && id!=itemId) continue;
if (!type.empty() && !itemType.empty() && type!=itemType) continue;
return &item;
}
return nullptr;
}

// Add a piece to what was already received. All the fields are kept, even unknown ones.
static void Merge (json& target, const json& piece) {
for (auto& [key, value]: piece.items()) {
if (value.is_null()) continue;
if (!target.contains(key) || target[key].type()!=value.type()) {
// The items of a new list may have to be merged together
if (!value.is_array()) {
target[key] = value;
continue;
}
target[key] = json::array();
}
json& t = target[key];
if (value.is_string()) {
// Some servers repeat the name of the function
if (IsWholeString(key) || (key=="name" && t==value)) {
if (!value.get_ref<const std::string&>().empty()) t = value;
}
else t.get_ref<std::string&>() += value.get_ref<const std::string&>();
}
else if (value.is_object()) Merge(t, value);
else if (value.is_array()) {
for (auto& item: value) {
json* existing = item.is_object()? FindItem(t, item) : nullptr;
if (existing) Merge(*existing, item);
else t.push_back(item);
}}
else t = value;
}}

void ChatStream::Append (const char* bytes, size_t size) {
if (!started) raw.append(bytes, size);
while (size>0) {
auto end = static_cast<const char*>(memchr(bytes, '\n', size));
size_t length = end? end - bytes : size;
line.append(bytes, length);
if (!end) break;
OnLine();
bytes += length +1;
size -= length +1;
}}

void ChatStream::Finish () {
// The last line or the last event may not be terminated
if (!line.empty()) OnLine();
OnEvent();
}

void ChatStream::OnLine () {
std::string l;
l.swap(line);
if (!l.empty() && l.back()=='\r') l.pop_back();
if (l.empty()) OnEvent();
// Other fields and comments, sent by some servers to keep the connection open, are ignored
else if (l.compare(0, 5, "data:")==0) {
if (!data.empty()) data += '\n';
data.append(l, l.size()>5 && l[5]==' '? 6 : 5, std::string::npos);
}}

void ChatStream::OnEvent () {
std::string d;
d.swap(data);
if (d.empty()) return;
started = true;
raw.clear();
if (d=="[DONE]") {
finished = true;
return;
}
json j = json::parse(d, nullptr, false);
if (!j.is_object()) {
if (error.empty()) error = "invalid event: " + d.substr(0, 200);
return;
}
auto err = j.find("error");
if (err!=j.end() && !err->is_null()) {
error = err->is_string()? err->get<std::string>() : err->is_object()? GetText(*err, "message") : "";
if (error.empty()) error = err->dump(-1, ' ', false, json::error_handler_t::replace);
}
// Usually in the last event, without choices
if (j.contains("usage") && j["usage"].is_object()) usage = j["usage"];
auto choices = j.find("choices");
if (choices==j.end() || !choices->is_array()) return;
for (auto& choice: *choices) {
if (!choice.is_object() || (choice.contains("index") && choice["index"]!=0)) continue;
auto delta = choice.find("delta");
if (delta!=choice.end() && delta->is_object()) Merge(message, *delta);
if (choice.contains("finish_reason") && !choice["finish_reason"].is_null()) finished = true;
}
content = GetText(message, "content");
}

json ChatStream::GetResponse () const {
if (!started) return json::parse(raw);
json m = message;
// Only used to put the pieces together
auto calls = m.find("tool_calls");
if (calls!=m.end() && calls->is_array()) for (auto& call: *calls) if (call.is_object()) call.erase("index");
json response = { {"choices", json::array({ { {"message", m} } })} };
if (usage.is_object()) response["usage"] = usage;
return response;
}
