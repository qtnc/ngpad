#ifndef _____STC_SYNTAX_HPP
#define _____STC_SYNTAX_HPP

/**
Configure syntax highlighting of a scintilla editor from the properties stc_lexer, stc_keywords_N, stc_<category>_style and stc_style_N.
To be called after the default style has been defined. Only colors and font attributes of the text are changed, never the text itself.
@param useColors false to set only font attributes, e.g. in high contrast mode
*/
void ApplySyntaxHighlighting (class wxStyledTextCtrl& stc, const class Properties& props, bool useColors);

#endif
