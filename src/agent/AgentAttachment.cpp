#include "AgentAttachment.hpp"
#include "AgentTools.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include <wx/base64.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/image.h>
#include <wx/log.h>
#include <wx/mstream.h>
#include<map>

using json = nlohmann::json;

// First line of the text part of each attachment
#define ATTACHMENT_HEADER "Attached file: "

// Types which can't be found from the content. A file whose extension is here is never sent as text.
static const std::map<std::string, std::string> TYPES = {
{ "wav", "audio/wav" }, { "mp3", "audio/mpeg" }, { "ogg", "audio/ogg" }, { "oga", "audio/ogg" }, { "opus", "audio/opus" }, { "flac", "audio/flac" },
{ "m4a", "audio/mp4" }, { "aac", "audio/aac" }, { "aiff", "audio/aiff" }, { "aif", "audio/aiff" },
{ "mp4", "video/mp4" }, { "webm", "video/webm" }, { "mov", "video/quicktime" }, { "mpeg", "video/mpeg" }, { "mpg", "video/mpeg" },
{ "avi", "video/x-msvideo" }, { "mkv", "video/x-matroska" },
{ "docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document" },
{ "xlsx", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet" },
{ "pptx", "application/vnd.openxmlformats-officedocument.presentationml.presentation" },
{ "doc", "application/msword" }, { "xls", "application/vnd.ms-excel" }, { "ppt", "application/vnd.ms-powerpoint" },
{ "odt", "application/vnd.oasis.opendocument.text" }, { "ods", "application/vnd.oasis.opendocument.spreadsheet" }, { "odp", "application/vnd.oasis.opendocument.presentation" },
{ "epub", "application/epub+zip" }, { "zip", "application/zip" }
};

static bool StartsWith (const std::string& s, const std::string& prefix, size_t pos = 0) {
return s.compare(pos, prefix.size(), prefix)==0;
}

// Type of the formats recognized by their first bytes, whatever the extension: servers refuse an image with a wrong type
static std::string DetectType (const std::string& data) {
if (StartsWith(data, "\x89PNG\r\n\x1A\n")) return "image/png";
if (StartsWith(data, "\xFF\xD8\xFF")) return "image/jpeg";
if (StartsWith(data, "GIF87a") || StartsWith(data, "GIF89a")) return "image/gif";
if (data.size()>12 && StartsWith(data, "RIFF") && StartsWith(data, "WEBP", 8)) return "image/webp";
if (StartsWith(data, "%PDF-")) return "application/pdf";
return "";
}

static json MakeTextPart (const std::string& text) {
return { {"type", "text"}, {"text", text} };
}

static json MakeDataPart (const std::string& name, const std::string& ext, const std::string& type, const std::string& data) {
std::string base64 = U(wxBase64Encode(data.data(), data.size()));
std::string url = "data:" + type + ";base64," + base64;
if (StartsWith(type, "image/")) return { {"type", "image_url"}, {"image_url", { {"url", url} }} };
if (StartsWith(type, "audio/")) return { {"type", "input_audio"}, {"input_audio", { {"data", base64}, {"format", ext} }} };
if (StartsWith(type, "video/")) return { {"type", "video_url"}, {"video_url", { {"url", url} }} };
return { {"type", "file"}, {"file", { {"filename", name}, {"file_data", url} }} };
}

static bool CheckSize (const std::string& name, unsigned long long size, size_t maxBytes, wxString& error) {
if (size<=maxBytes) return true;
error = U(format(GetTranslation("AgentAttachTooBig"), name, maxBytes / 1000000.0));
return false;
}

static bool ToPNG (const wxImage& image, std::string& data) {
if (!wxImage::FindHandler(wxBITMAP_TYPE_PNG)) wxImage::AddHandler(new wxPNGHandler());
wxMemoryOutputStream out;
if (!image.IsOk() || !image.SaveFile(out, wxBITMAP_TYPE_PNG)) return false;
data.resize(out.GetSize());
out.CopyTo(&data[0], data.size());
return true;
}

bool AgentAttachment::FromFile (const wxString& path, size_t maxBytes, AgentAttachment& attachment, wxString& error) {
wxLogNull noLog;
wxFileName fn(path);
std::string name = U(fn.GetFullName()), ext = U(fn.GetExt().Lower()), data;
wxFile file;
if (!wxFileExists(path) || !file.Open(path, wxFile::read)) {
error = U(format(GetTranslation("AgentAttachError"), name));
return false;
}
// Before reading anything
if (!CheckSize(name, file.Length(), maxBytes, error)) return false;
data.resize(file.Length());
if (!data.empty() && file.Read(&data[0], data.size())!=static_cast<ssize_t>(data.size())) {
error = U(format(GetTranslation("AgentAttachError"), name));
return false;
}
file.Close();
std::string type = DetectType(data), header = ATTACHMENT_HEADER + name;
auto known = TYPES.find(ext);
if (type.empty() && known!=TYPES.end()) type = known->second;
wxString text;
if (type.empty() && ReadWorkspaceTextFile(path, text)) {
std::string content = U(text);
if (!CheckSize(name, content.size(), maxBytes, error)) return false;
attachment = { name, json::array({ MakeTextPart(header + "\n\n" + content) }) };
return true;
}
// Servers don't know these formats
if (type.empty() && (ext=="bmp" || ext=="dib")) {
wxMemoryInputStream in(data.data(), data.size());
if (ToPNG(wxImage(in, wxBITMAP_TYPE_BMP), data)) type = "image/png";
}
if (type.empty()) type = "application/octet-stream";
attachment = { name, json::array({ MakeTextPart(header), MakeDataPart(name, ext, type, data) }) };
return true;
}

bool AgentAttachment::FromImage (const wxImage& image, const std::string& name, size_t maxBytes, AgentAttachment& attachment, wxString& error) {
std::string data;
if (!ToPNG(image, data)) {
error = U(format(GetTranslation("AgentAttachError"), name));
return false;
}
if (!CheckSize(name, data.size(), maxBytes, error)) return false;
attachment = { name, json::array({ MakeTextPart(ATTACHMENT_HEADER + name), MakeDataPart(name, "png", "image/png", data) }) };
return true;
}

json MakeMessageContent (const std::string& text, const AgentAttachments& attachments) {
if (attachments.empty()) return text;
json content = json::array({ MakeTextPart(text) });
for (auto& a: attachments) for (auto& part: a.parts) content.push_back(part);
return content;
}

static bool IsTextPart (const json& part) {
return part.is_object() && part.contains("text") && part["text"].is_string();
}

std::string GetContentText (const json& content) {
if (content.is_string()) return content.get<std::string>();
return content.is_array() && !content.empty() && IsTextPart(content[0])? content[0]["text"].get<std::string>() : std::string();
}

AgentAttachments GetContentAttachments (const json& content) {
AgentAttachments attachments;
if (!content.is_array()) return attachments;
const std::string header = ATTACHMENT_HEADER;
for (size_t i=0; i<content.size(); i++) {
auto& part = content[i];
if (i==0 && IsTextPart(part)) continue;
std::string text = IsTextPart(part)? part["text"].get<std::string>() : "";
bool start = StartsWith(text, header);
// Without header only in a file written by hand
if (start || attachments.empty()) attachments.push_back({ start? text.substr(header.size(), text.find('\n') - header.size()) : "?", json::array() });
attachments.back().parts.push_back(part);
}
return attachments;
}

json GetAttachmentNames (const AgentAttachments& attachments) {
json names = json::array();
for (auto& a: attachments) names.push_back(a.name);
return names;
}

json SimplifyContent (const json& content) {
if (!content.is_array()) return content;
std::string text;
for (auto& part: content) {
if (!IsTextPart(part)) return content;
text += (text.empty()? "" : "\n\n") + part["text"].get<std::string>();
}
return text;
}
