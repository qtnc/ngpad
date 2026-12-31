---
title: .editorconfig support
---

## Standard directives

Key | Value type | Default value | Description
-----|-----|-----|-----
charset | string | defined in configuration | Character encoding of the file
indent_style: | tab, space | defined in configuration | Type of indentation
indent_size | integer | defined in configuration  | Number of spaces of a level of indentation when indenting with spaces. If it is defined, the indentation of the file isn't detected. Otherwise, the indentation found in the file takes precedence over `indent_style`, which is only used if nothing is indented in the file.
insert_final_newline | boolean | false | Whether or not to automatically insert a final blank line at the end of the file
line_Ending | crlf, lf, cr, ls, ps, rs, nel, nul | defined in configuration  | Type of line ending to use in the file
tab_width | integer | value of indent_size, or 8 | Width of a tab on the screen, in number of characters. The content of the file is not affected.
trim_trailing_whitespace | boolean | false | Whether to automatically remove blank characters at the end of each line

## Non-standard directives

Key | Value type | Default value | Description
-----|-----|-----|-----
block_type | indentation, brace, xml, regex | indentation | Way to delimit blocks of code, for use with tree-based navigation with Alt+arrow keys
camel_case_words | boolean | true | Whether to handle camel case words when moving the cursor by word with Ctrl+Left/Right
editor | raw, rich1, rich2, stc  | rich2 | Type of text editor to use (see below)
include | string | | Another configuration file to include in place. Path is always relative to the current file. Can be repeated multiple times.
line_wrap | boolean | false | Whether to automatically wrap long lines (true), or use horizontal scrollbar (false)
marker_type | none, regex, markdown, xml, html | none | Type of marker, used for F2/Shift+F2 navigation and in the tree jump list
plugin | string | | Name of a plugin to load, whether a DLL without extension or a name that will be passed to lua require() function. Can be repeated multiple times.
spell_check | boolean | false | Activate spell check; editor must be rich2
spell_check_language | string | | Language of the spell checker
unindent_with_backspace | boolean | false | Effect when pressing backspace at the beginning of the line: unindent one level (true) or erase to previous line (false)
word_separators | string | native | Characters to use as word separators, affect the behavior of Ctrl+Left/Right; the native behavior of the underlying control is taken unmodified if set to "native" or empty string.


## Editor type
- raw: very fast in loading big files, but don't allow any formatting
- rich1: old version of rich text field, slower but allow basic formatting, not recommended by WXWidgets
- rich2: rich text field, slower but allows basic formatting
- stc: scintilla text editor, fast and good formatting, but no advanced keyboard navigation and not 100% accessible to screen readers

## Visual settings
These settings only affect the display. When they aren't set, the appearance is the one of the system or of the underlying control, as defined by the `appearance` directive of the main configuration.
They are read when the file is opened; close and reopen the file to see a change.

### All types of editor

Key | Value type | Default value | Description
-----|-----|-----|-----
background_color | color | | Background color of the text area
font_face | string | | Name of the font, for example `Consolas`; ignored if the font isn't installed
font_size | integer | | Size of the font, in points
font_weight | integer | | Weight of the font, from 1 to 1000: 400 is normal, 700 is bold
margin_left | integer | | Blank space between the left edge and the text, in pixels
margin_right | integer | | Blank space between the text and the right edge, in pixels
text_color | color | | Color of the text

See also `tab_width` in standard directives. `font_face`, `font_size` and `font_weight` can be set independently from each other.

### stc only
The following settings have no effect with other types of editor.

Key | Value type | Default value | Description
-----|-----|-----|-----
stc_caret_blink | integer | | Time between two blinks of the caret, in milliseconds; 0 for a caret which doesn't blink
stc_caret_color | color | value of text_color | Color of the caret
stc_caret_width | integer | 1 | Width of the caret in pixels, from 1 to 3
stc_current_line_color | color | | Background color of the line where the caret is
stc_edge_color | color | | Color of the vertical line enabled by `stc_edge_column`
stc_edge_column | integer | | Draw a vertical line at the given column, to notice lines that are too long; the text isn't cut
stc_indent_guides | boolean | false | Draw a thin vertical line at each level of indentation. The levels are based on `tab_width`.
stc_line_numbers | boolean | false | Show line numbers in a column at the left of the text
stc_line_spacing | integer | 0 | Additional space between lines, in pixels
stc_selection_color | color | | Background color of the selected text
stc_selection_text_color | color | | Color of the selected text
stc_show_whitespace | boolean | false | Draw dots in place of spaces and arrows in place of tabs; the text itself isn't modified
stc_lexer | string | none | Language to use for syntax highlighting (see below)
stc_wrap_indent | none, same, indent | none | When `line_wrap` is true, indentation of the continuation of a wrapped line: none, same as the beginning of the line, or one more level
stc_wrap_symbol | none, start, end, both | none | When `line_wrap` is true, draw a symbol where a line is wrapped: at the end of the cut line, at the start of its continuation, or both

### Syntax highlighting (stc only)
`stc_lexer` selects the language, which must be one supported by scintilla:

- cpp: C, C++, and also C#, Java, JavaScript and TypeScript
- html or php: HTML, including the JavaScript and PHP code it contains
- bash, css, json, lua, markdown, python, sql, xml, yaml
- none: no syntax highlighting

Other languages of scintilla can be used by giving their name, but their colors may have to be defined with `stc_style_N`.

Key | Value type | Default value | Description
-----|-----|-----|-----
stc_keywords_N | string | | List of keywords number N, from 1 to 9, separated by spaces. Unlike other directives, upper and lower case are preserved. The meaning of each list depends on the language: usually 1 for keywords and 2 for usual types and functions; for html and php, 2 for JavaScript and 5 for PHP.
stc_attribute_style | style | | Attributes in HTML and XML, properties in CSS, keys in JSON and YAML
stc_builtin_style | style | | Usual types and functions, given by keyword lists other than the first one
stc_comment_style | style | | Comments
stc_definition_style | style | | Name of the class or function being defined in Python, classes and identifiers in CSS
stc_emphasis_style | style | italic | Emphasis in Markdown
stc_error_style | style | | Errors, such as a string that isn't closed
stc_heading_style | style | | Headings in Markdown; only the `#` signs are concerned, not the text of the heading
stc_keyword_style | style | | Keywords
stc_link_style | style | | Links in Markdown
stc_number_style | style | | Numbers
stc_operator_style | style | | Operators and punctuation
stc_preprocessor_style | style | | Preprocessor directives, decorators
stc_string_style | style | | Strings and regular expressions, code in Markdown
stc_strong_style | style | bold | Strong emphasis in Markdown
stc_tag_style | style | | HTML and XML tags, elements in CSS
stc_variable_style | style | | Variables in PHP, bash and CSS
stc_style_N | style | | Style number N of scintilla for the current language, from 0 to 255, when categories above aren't precise enough

A style is made of one or more of the following items, separated by spaces. What isn't specified keeps its default value.

- a color for the text, such as `#0000ff`
- `back:` followed by a color, for the background
- `bold`, `italic`, `underline`
- `none`, at the first place, to discard the default style

For example:

```
stc_comment_style=#008000 italic
stc_keyword_style=none bold
```

Default colors are chosen depending on whether the background is light or dark.
Languages embedded in strings, such as SQL or HTML, are displayed as strings.

### Colors
Colors are given in the form `#rrggbb`, for example `#ffff00` for yellow, or by an english name such as `yellow`.
When defining only one of `text_color` and `background_color`, make sure that the text remains readable with the other one, which may vary depending on light or dark mode.
All colors are ignored when the high contrast mode of Windows is active.

### Screen readers
These settings don't change the text, the position of the caret, nor the keyboard commands. However:

- The font, the line spacing and the margins change how many lines fit on the screen, and so how far Page up and Page down go. If `line_wrap` is true, they also change where lines are wrapped, exactly as when resizing the window.
- Screen readers can report the font and the colors, if they are configured to do so or when asked for. With syntax highlighting, there can be many changes on a single line.

## Block types
Indicates how to detect blocks of code. This is most notably used when navigating with Alt+arrow keys.

- brace: a block is delimited with braces `{` `}`
- indentation: a block is delimited by a number of lines having the same indentation level
- regex: blocks are detected with regular expressions (see below)
- xml: a block is given by an XML tag

### Regex blocks
Use the following directives to configure block detection with regular expressions.
Block delimiters are always matched line by line.

Key | Value type | Default value | Description
-----|-----|-----|-----
block_blank_regex | regex | | Regex denoting the equivalent of a blank line when matched
block_close_regex | regex | | Regex matching a block closing
block_open_regex | regex | | Regex matching a block opening


## Marker types
Indicate how to detect markers, which are displayed in the tree jump list, and used when navigating with F2 and Shift+F2 to go to the next or previous marker.

- none: don't use markers; the tree jump list will remain empty and F2/Shift+F2 will not work
- html: use HTML elements as markers
- markdown: use markdown-style headings as markers
- regex: use regular expressions to find out markers, see below
- xml: use XML elements as markers

### Regex markers
Use the following directives to configure marker detection with regular expressions

Key | Value type | Default value | Description
-----|-----|-----|-----
marker_branch_regex | regex | | Regex to find out the name of the marker, for blocks that can be nested (branch nodes)
marker_branch_display_name_index | integer | 1 | 1-based capturing group index of the branch regex to be used as the name displayed in the tree jump list
marker_branch_name_index | integer | 1 | 1-based capturing group index of the branch regex to be used in find commands such as in quick jump
marker_exclude_regex | regex | | When a marker is matched by branch or leaf regex, skip/ignore it if it is also matched by this exclusion regex
marker_leaf_regex | regex | | Regex to find out the name of the marker, for blocks that cannot be nested (leaf nodes)
marker_leaf_display_name_index | integer | 1 | 1-based capturing group index of the leaf regex to be used as the name displayed in the tree jump list
marker_leaf_name_index | integer | 1 | 1-based capturing group index of the leaf regex to be used in find commands such as in quick jump
marker_split_regex  | regex | | Regex used to split potential markers
