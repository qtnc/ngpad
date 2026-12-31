#include "STCSyntax.hpp"
#include "../common/Properties.hpp"
#include "../common/wxUtils.hpp"
#include "../common/stringUtils.hpp"
#include <wx/stc/stc.h>
#include<map>

#define MAX_KEYWORD_SETS 9
#define MAX_STYLES 256

struct SyntaxStyle {
wxColour color, background;
bool bold=false, italic=false, underline=false;
};

struct SyntaxCategory {
const char *name, *light, *dark;
};

/** Default styles by category, for light and dark backgrounds */
static const SyntaxCategory CATEGORIES[] = {
{ "attribute", "#a02020", "#9cdcfe" },
{ "builtin", "#7030a0", "#c792ea" },
{ "comment", "#007000", "#7cb668" },
{ "definition", "#795e26", "#dcdcaa" },
{ "emphasis", "italic", "italic" },
{ "error", "#d00000", "#ff7070" },
{ "heading", "#0000c0 bold", "#6cb6ff bold" },
{ "keyword", "#0000c0", "#6cb6ff" },
{ "link", "#0050b0 underline", "#80c0ff underline" },
{ "number", "#086048", "#b5cea8" },
{ "operator", "", "" },
{ "preprocessor", "#804000", "#d0a0d0" },
{ "string", "#a31515", "#e0a080" },
{ "strong", "bold", "bold" },
{ "tag", "#800000", "#6cb6ff" },
{ "variable", "#005f87", "#9cdcfe" }
};

/** Categories of the styles of lexers that don't describe them by themselves */
static const std::map<int, std::map<int, const char*>> LEXER_STYLES = {
{ wxSTC_LEX_CSS, {
{ wxSTC_CSS_TAG, "tag" }, { wxSTC_CSS_CLASS, "definition" }, { wxSTC_CSS_ID, "definition" },
{ wxSTC_CSS_PSEUDOCLASS, "builtin" }, { wxSTC_CSS_UNKNOWN_PSEUDOCLASS, "builtin" }, { wxSTC_CSS_EXTENDED_PSEUDOCLASS, "builtin" },
{ wxSTC_CSS_PSEUDOELEMENT, "builtin" }, { wxSTC_CSS_EXTENDED_PSEUDOELEMENT, "builtin" },
{ wxSTC_CSS_OPERATOR, "operator" }, { wxSTC_CSS_COMMENT, "comment" }, { wxSTC_CSS_VALUE, "string" },
{ wxSTC_CSS_IDENTIFIER, "attribute" }, { wxSTC_CSS_UNKNOWN_IDENTIFIER, "attribute" }, { wxSTC_CSS_IDENTIFIER2, "attribute" }, { wxSTC_CSS_IDENTIFIER3, "attribute" }, { wxSTC_CSS_EXTENDED_IDENTIFIER, "attribute" },
{ wxSTC_CSS_IMPORTANT, "keyword" }, { wxSTC_CSS_DIRECTIVE, "preprocessor" }, { wxSTC_CSS_GROUP_RULE, "preprocessor" },
{ wxSTC_CSS_DOUBLESTRING, "string" }, { wxSTC_CSS_SINGLESTRING, "string" }, { wxSTC_CSS_ATTRIBUTE, "attribute" }, { wxSTC_CSS_VARIABLE, "variable" }
}},
{ wxSTC_LEX_JSON, {
{ wxSTC_JSON_NUMBER, "number" }, { wxSTC_JSON_STRING, "string" }, { wxSTC_JSON_STRINGEOL, "error" }, { wxSTC_JSON_PROPERTYNAME, "attribute" },
{ wxSTC_JSON_ESCAPESEQUENCE, "string" }, { wxSTC_JSON_LINECOMMENT, "comment" }, { wxSTC_JSON_BLOCKCOMMENT, "comment" }, { wxSTC_JSON_OPERATOR, "operator" },
{ wxSTC_JSON_URI, "string" }, { wxSTC_JSON_COMPACTIRI, "string" }, { wxSTC_JSON_KEYWORD, "keyword" }, { wxSTC_JSON_LDKEYWORD, "keyword" }, { wxSTC_JSON_ERROR, "error" }
}},
{ wxSTC_LEX_MARKDOWN, {
{ wxSTC_MARKDOWN_STRONG1, "strong" }, { wxSTC_MARKDOWN_STRONG2, "strong" }, { wxSTC_MARKDOWN_EM1, "emphasis" }, { wxSTC_MARKDOWN_EM2, "emphasis" },
{ wxSTC_MARKDOWN_HEADER1, "heading" }, { wxSTC_MARKDOWN_HEADER2, "heading" }, { wxSTC_MARKDOWN_HEADER3, "heading" },
{ wxSTC_MARKDOWN_HEADER4, "heading" }, { wxSTC_MARKDOWN_HEADER5, "heading" }, { wxSTC_MARKDOWN_HEADER6, "heading" },
{ wxSTC_MARKDOWN_ULIST_ITEM, "operator" }, { wxSTC_MARKDOWN_OLIST_ITEM, "operator" }, { wxSTC_MARKDOWN_HRULE, "operator" },
{ wxSTC_MARKDOWN_BLOCKQUOTE, "comment" }, { wxSTC_MARKDOWN_LINK, "link" },
{ wxSTC_MARKDOWN_CODE, "string" }, { wxSTC_MARKDOWN_CODE2, "string" }, { wxSTC_MARKDOWN_CODEBK, "string" }
}},
{ wxSTC_LEX_SQL, {
{ wxSTC_SQL_COMMENT, "comment" }, { wxSTC_SQL_COMMENTLINE, "comment" }, { wxSTC_SQL_COMMENTDOC, "comment" }, { wxSTC_SQL_COMMENTLINEDOC, "comment" },
{ wxSTC_SQL_SQLPLUS_COMMENT, "comment" }, { wxSTC_SQL_COMMENTDOCKEYWORD, "comment" }, { wxSTC_SQL_COMMENTDOCKEYWORDERROR, "comment" },
{ wxSTC_SQL_NUMBER, "number" }, { wxSTC_SQL_WORD, "keyword" }, { wxSTC_SQL_WORD2, "builtin" },
{ wxSTC_SQL_USER1, "builtin" }, { wxSTC_SQL_USER2, "builtin" }, { wxSTC_SQL_USER3, "builtin" }, { wxSTC_SQL_USER4, "builtin" },
{ wxSTC_SQL_STRING, "string" }, { wxSTC_SQL_CHARACTER, "string" }, { wxSTC_SQL_SQLPLUS, "preprocessor" }, { wxSTC_SQL_SQLPLUS_PROMPT, "preprocessor" },
{ wxSTC_SQL_OPERATOR, "operator" }, { wxSTC_SQL_QOPERATOR, "operator" }, { wxSTC_SQL_QUOTEDIDENTIFIER, "variable" }
}},
{ wxSTC_LEX_YAML, {
{ wxSTC_YAML_COMMENT, "comment" }, { wxSTC_YAML_IDENTIFIER, "attribute" }, { wxSTC_YAML_KEYWORD, "keyword" }, { wxSTC_YAML_NUMBER, "number" },
{ wxSTC_YAML_REFERENCE, "variable" }, { wxSTC_YAML_DOCUMENT, "preprocessor" }, { wxSTC_YAML_TEXT, "string" }, { wxSTC_YAML_ERROR, "error" }, { wxSTC_YAML_OPERATOR, "operator" }
}}
};

/** Find the category of a style, from the description given by the lexer when there is one; return an empty string if the style has no category */
static std::string GetStyleCategory (const wxStyledTextCtrl& stc, int lexer, int style) {
auto table = LEXER_STYLES.find(lexer);
if (table!=LEXER_STYLES.end()) {
auto it = table->second.find(style);
return it==table->second.end()? "" : it->second;
}
if (style>=stc.GetNamedStyles()) return "";
std::string name = U(stc.NameOfStyle(style));
auto tags = split(U(stc.TagsOfStyle(style)), " ", true);
auto has = [&](const char* tag){ return std::find(tags.begin(), tags.end(), tag)!=tags.end(); };
if (has("comment")) return "comment";
if (has("error")) return "error";
// These ones are only described as identifiers, or don't have the expected description
if (ends_with(name, "_CLASSNAME") || ends_with(name, "_DEFNAME")) return "definition";
if (ends_with(name, "VARIABLE") || ends_with(name, "_SCALAR") || ends_with(name, "_PARAM")) return "variable";
if (has("preprocessor")) return "preprocessor";
if (has("keyword") || has("label")) return "keyword";
if (has("string") || has("regex")) return "string";
if (has("literal")) return "number";
if (has("tag")) return "tag";
if (has("attribute")) return "attribute";
if (has("operator")) return "operator";
// In HTML, they are all the identifiers of scripts rather than the ones of a list
if (lexer!=wxSTC_LEX_HTML && has("identifier") && (contains(name, "_WORD") || ends_with(name, "_GLOBALCLASS"))) return "builtin";
return "";
}

/** Parse a style such as "#0000ff bold back:#ffffff". What isn't specified is left unchanged; "none" resets everything. */
static void ParseStyle (SyntaxStyle& style, const std::string& spec) {
for (auto& item: split(spec, " \t", true)) {
if (item.empty()) continue;
else if (item=="none") style = SyntaxStyle();
else if (item=="bold") style.bold = true;
else if (item=="italic") style.italic = true;
else if (item=="underline") style.underline = true;
else {
bool back = starts_with(item, "back:");
wxColour color;
if (color.Set(U(back? item.substr(5) : item))) (back? style.background : style.color) = wxColour(color.Red(), color.Green(), color.Blue());
}}}

static void ApplyStyle (wxStyledTextCtrl& stc, int index, const SyntaxStyle& style, bool useColors) {
if (useColors && style.color.IsOk()) stc.StyleSetForeground(index, style.color);
if (useColors && style.background.IsOk()) stc.StyleSetBackground(index, style.background);
// Don't reset the weight defined for the whole text by font_weight
if (style.bold) stc.StyleSetBold(index, true);
if (style.italic) stc.StyleSetItalic(index, true);
if (style.underline) stc.StyleSetUnderline(index, true);
}

void ApplySyntaxHighlighting (wxStyledTextCtrl& stc, const Properties& props, bool useColors) {
std::string lexerName = props.get("stc_lexer", "none");
if (lexerName.empty() || lexerName=="none") return;
if (lexerName=="html" || lexerName=="php") lexerName = "hypertext";
stc.SetLexerLanguage(U(lexerName));
int lexer = stc.GetLexer();
if (lexer==wxSTC_LEX_CONTAINER || lexer==wxSTC_LEX_NULL) return;

// JavaScript template strings; the backquote has no meaning in other languages handled by this lexer
if (lexer==wxSTC_LEX_CPP) stc.SetProperty("lexer.cpp.backquoted.strings", "1");
for (int i=0; i<MAX_KEYWORD_SETS; i++) {
std::string keywords = props.get("stc_keywords_" + std::to_string(i+1), "");
if (!keywords.empty()) stc.SetKeyWords(i, U(keywords));
}

wxColour back = stc.StyleGetBackground(wxSTC_STYLE_DEFAULT);
bool dark = back.GetLuminance() < 0.5;
std::map<std::string, SyntaxStyle> categories;
for (auto& category: CATEGORIES) {
auto& style = categories[category.name];
ParseStyle(style, dark? category.dark : category.light);
ParseStyle(style, props.get(std::string("stc_") + category.name + "_style", ""));
}

for (int i=0; i<MAX_STYLES; i++) {
// Reserved for the control itself: default text, line numbers, etc.
if (i>=wxSTC_STYLE_DEFAULT && i<=wxSTC_STYLE_LASTPREDEFINED) continue;
SyntaxStyle style;
auto it = categories.find(GetStyleCategory(stc, lexer, i));
if (it!=categories.end()) style = it->second;
ParseStyle(style, props.get("stc_style_" + std::to_string(i), ""));
ApplyStyle(stc, i, style, useColors);
}}
