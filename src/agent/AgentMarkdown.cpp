#include "AgentMarkdown.hpp"
#include "../common/stringUtils.hpp"
#include "../md4c/md4c-html.h"
#include<algorithm>

#define HEADING_SHIFT 2

std::string EscapeHtml (const std::string& text) {
std::string out;
out.reserve(text.size() + text.size() / 8);
for (char c: text) switch(c) {
case '&': out += "&amp;"; break;
case '<': out += "&lt;"; break;
case '>': out += "&gt;"; break;
case '"': out += "&quot;"; break;
case '\'': out += "&#39;"; break;
default: out += c; break;
}
return out;
}

static void AppendOutput (const MD_CHAR* text, MD_SIZE size, void* out) {
static_cast<std::string*>(out)->append(text, size);
}

std::string MarkdownToHtml (const std::string& markdown) {
std::string html;
html.reserve(markdown.size() + markdown.size() / 4);
unsigned flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_NOHTML;
if (0!=md_html(markdown.data(), markdown.size(), AppendOutput, &html, flags, 0)) return "<pre>" + EscapeHtml(markdown) + "</pre>\n";
// As raw HTML is escaped, these tags can only be the ones written by md4c. From the lowest level, so that no heading is shifted twice.
for (int level=6; level>=1; level--) {
std::string from = "h" + std::to_string(level) + ">", to = "h" + std::to_string(std::min(level + HEADING_SHIFT, 6)) + ">";
replace_all(html, "<" + from, "<" + to);
replace_all(html, "</" + from, "</" + to);
}
return html;
}
