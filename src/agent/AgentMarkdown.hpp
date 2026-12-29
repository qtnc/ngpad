#ifndef _____AGENT_MARKDOWN_HPP
#define _____AGENT_MARKDOWN_HPP
#include<string>

// Convert an answer of the model (Markdown, UTF-8) to an HTML fragment. Raw HTML is shown as text.
// Headings are shifted by two levels, as the title of each message is a h2.
std::string MarkdownToHtml (const std::string& markdown);
// Text which isn't Markdown (prompts, tools, errors...)
std::string EscapeHtml (const std::string& text);

#endif
