#ifndef _____AGENT_ATTACHMENT_HPP
#define _____AGENT_ATTACHMENT_HPP
#include "../common/wxUtils.hpp"
#include "nlohmann/json.hpp"
#include<string>
#include<vector>

class wxImage;

// File sent with a message. Any type is accepted: what the model or the server can't use is told by them, not guessed here.
// In the API format, it is a text part giving its name, with the content of a text file, followed by the data of another file.
struct AgentAttachment {
std::string name;
nlohmann::json parts;

// Text files are read as by the tools: the content of the editor if the file is open, otherwise the file with its encoding.
static bool FromFile (const wxString& path, size_t maxBytes, AgentAttachment& attachment, wxString& error);
static bool FromImage (const wxImage& image, const std::string& name, size_t maxBytes, AgentAttachment& attachment, wxString& error);
};
typedef std::vector<AgentAttachment> AgentAttachments;

// Content of a message of the user in the API format: a string, or an array of parts if there are attachments. The first part is then the text of the user.
nlohmann::json MakeMessageContent (const std::string& text, const AgentAttachments& attachments);
// Text written by the user in a content, without the attachments
std::string GetContentText (const nlohmann::json& content);
AgentAttachments GetContentAttachments (const nlohmann::json& content);
// Array of the names, for the journal
nlohmann::json GetAttachmentNames (const AgentAttachments& attachments);
// Content to send: a string if there are only texts, because some servers only accept arrays for images
nlohmann::json SimplifyContent (const nlohmann::json& content);

#endif
