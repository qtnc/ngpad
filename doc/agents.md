---
title: AI agents
---

An AI agent is a conversation with a language model which can read and modify the files of a project, called the workspace.
The model is accessed through an HTTP API compatible with the OpenAI chat completions format. It can be a local server (LM Studio, Ollama, llama.cpp, etc.) or an online service.

## Opening an agent

Press F11, or use the AI agent item of the Tools menu.

The workspace root is the workspace root of the active document, as determined by `workspace_root_indicators` in config.ini. If the active document isn't saved in a file, a dialog box asks you to choose a directory.
The workspace root of an agent can't be changed. Outside of it, the agent must ask you before accessing any file, unless the file is listed in `readablePaths` or `writablePaths` (see Paths below).

Each time you press F11, a new conversation is opened in a new window, even if other conversations are already open for the same workspace. Each window has its own conversation, and can use another agent. To go from one window to another, use Alt+Tab: each conversation window appears in the taskbar.

If several agents are configured, a dialog box asks you which one to use.

Shift+F11, or the Open an agent conversation item of the Tools menu, opens a saved conversation (see Saving conversations below).

## Conversation window

The window contains, from top to bottom and in the order of Tab:

- the list of conversations, on the left (see List of conversations below);
- the current conversation, shown as a web page;
- the field where you write your message;
- the buttons Send, Stop, Attach, Model, Effort and Menu.

When the window opens, the focus is in the message field. Write your message and press Ctrl+Enter, or the Send button; Enter alone inserts a new line.
While the agent is working, you can prepare your next message, but not send it. The beginning of the work, the beginning of the answer and its end are announced by your screen reader, even if you are in another window. If the request fails or is cancelled, your message comes back to the field, unless you have started to write another one.

Shortcut | Action
-----|-----
Ctrl+Enter | Send the message, from the message field
Shift+Escape | Cancel the pending request
F6 / Shift+F6 | Go to the next / previous part of the window: list, conversation, message field
Ctrl+M | Choose the model
Ctrl+Shift+L | Clear the conversation
Ctrl+S | Save the conversation
Ctrl+Shift+S | Save the conversation under another name, or export it as Markdown or text
Ctrl+O | Open a saved conversation from a file
Shift+F10 or Menu key, in the conversation | Open the menu. It is the same as the one of the Menu button, with Copy and Select all in addition

These shortcuts, as well as Alt with the underlined letter of a button or a field, work wherever the focus is in the window, except Ctrl+Enter and the menu.

Escape does nothing in the conversation window, to avoid closing it by accident. Closing the window (Alt+F4, or Close the conversation in the menu) closes the conversation; since it is saved automatically, you can open it again later. If the agent is working, you are asked to confirm first: the exchange in progress is then lost.

### Reading the conversation

Read the conversation with the usual commands of your screen reader for web pages. Each of your messages, each answer and each error begins with a level 1 heading, with its date and time: press H or 1 to go from one to the next, and Shift with the same key to go back. The headings written by the model are at lower levels. The format of the date is given by `agent_date_format` in config.ini (see below).

Answers appear while the model is writing them: you can start to read without waiting for the end, and what you have already read doesn't move. The page is updated about once per second. To only show answers once complete, set `stream` to `false` in the configuration of the agent.

Answers are written by the model in Markdown, and shown with their headings, lists, tables, links and code blocks; HTML tags are shown as text. Each tool call made by the agent is shown on a single line, with its name, its parameters, and the first line of its result. When the model writes something before calling tools, this text is shown before them, as an answer.

If you cancel the request, or if it fails in the middle of an answer, the part already received stays in the conversation, under a heading telling that the answer is incomplete, followed by the error. You can read and copy it, but the model won't know it in the next messages.

- Press Enter on a link to open it in your web browser. A link which isn't a complete address, for example a file name, can't be opened: you only hear a beep.
- The Copy this message button, at the end of each answer, copies the answer in Markdown, as written by the model. The menu can also copy the last answer or, when it is opened with a right click, the message under the mouse.

When the server gives the reasoning of the model, it is shown once the answer is complete, before its text, in a single block for all the steps of the exchange. The block is closed at first: press Enter on its title to open it. The reasoning is neither copied with the message nor exported.

When the server reports it, the number of tokens used is shown after the answer: input tokens (and, if the server indicates it, how many of them were read from the prompt cache) and output tokens. When the agent has called tools, an answer requires several requests: the counts are then summed over all of them. Since the whole conversation is sent again with each request, input tokens grow with the length of the conversation. The `/tokens` command shows the totals since the beginning of the conversation, including requests of exchanges which failed, were cancelled or removed with `/undo`; `/clear` resets them.

The conversation is displayed with Microsoft Edge WebView2, which is normally present on Windows 10 and 11. If it is missing, or if `WebView2Loader.dll` isn't next to the application, the engine of Internet Explorer is used instead: everything works the same way, but some screen readers may read nothing until you click in the conversation. In this case, install the WebView2 runtime from the website of Microsoft.

### Attaching files

The Attach button, or Attach files in the menu, lets you choose one or several files to send with your next message. The button then shows how many files are attached; press it again to add other files, or to remove some. You can also paste, in the message field, files copied in the Windows explorer, or an image such as a screenshot. You must write a message to send with the files.

Any file can be attached. NGPad doesn't check in advance whether the model can use it, as servers don't always tell it:

File | How it is sent
-----|-----
Text, in any encoding supported by the editor | As text, after your message: it works with all models. If the file is open in the editor, its content in the editor is used, even if it isn't saved
Image | As an image (`image_url`). PNG, JPEG, GIF and WebP images are sent as they are; BMP images are converted to PNG
Audio | As a sound (`input_audio`)
Video | As a video (`video_url`), a format specific to some services such as OpenRouter
PDF, Office documents and any other file | As a file (`file`)

- If the server refuses a file, its error is shown in the conversation, and your message and its files come back, so that you can remove the file or choose another model.
- Some servers ignore what they don't know instead of refusing it. The name of each file is therefore also sent as text, so that the model can tell you that it hasn't received the content.
- If you go on with a model which can't read the files already in the conversation, all requests may be refused: go back to the previous model, or remove the exchange with `/undo`.

The files are saved inside the conversation, and sent again with each request, as the rest of the conversation: large files make it slower and use more tokens. The size of each file is limited by `attachmentMaxBytes` (see Limits in the Configuration section). `/retry` sends the files again; commands leave the attached files for the next message.

### Model and reasoning level

The Model button shows the current model and lets you choose another one, as Ctrl+M. The Effort button shows the reasoning level and lets you choose among the levels of the current model; it is disabled if the level can't be chosen with this model. If you choose a model which doesn't have the current level, the level goes back to the default.

Models are sorted alphabetically. Those which can't read or write text, according to the server, aren't listed, but `/model name` accepts them.

### List of conversations

The list contains the saved conversations of the same agent and the same workspace as the window, found in the conversations directory (see `conversationsDir` in the Configuration section). It shows their title, or the beginning of their first message if they have no title, and the date of their last message. The most recent one comes first.

Moving in the list with the arrows doesn't open anything.

Key | Action
-----|-----
Enter or double-click | Open the conversation in this window. The current one stays in its file, and a message you have started to write stays in the message field. It isn't possible while the agent is working
Shift+Enter or Shift+double-click | Open the conversation in a new window
F2 | Change the title of the conversation, directly in the list. Remove the title to show the beginning of the first message again
Delete | Move the conversation to the trash, after confirmation. If it is the one shown in the window, the window starts a new conversation

A conversation already open in another window isn't opened twice: this window is shown instead. It can be renamed, but not deleted, as long as this window is open.

Conversations of other agents aren't listed, since they don't have the same tools and permissions; neither are those saved elsewhere, nor those of an agent whose `name` has been changed in the configuration. Open them with Ctrl+O.

### Commands typed as messages

The following commands can be typed instead of a message:

Command | Effect
-----|-----
`/clear` | Start a new conversation in the same window. A title given with `/title` is kept
`/model` | List available models
`/model name` | Use another model
`/refresh` | Ask the server for its list of models again, without waiting for the end of the cache (see `modelCacheHours` in the Configuration section). If it fails, the previous list is kept
`/effort` | Show the current reasoning level and the possible levels
`/effort level` | Change the reasoning level, for example `/effort high`, or `/effort default` to send no level and let the server choose (see Reasoning level in the Configuration section). It is saved with the conversation
`/undo` | Remove the last exchange (your message and the answer) from the conversation
`/retry` | Remove the last exchange and send the same message again
`/save` | Save the conversation, as Ctrl+S
`/title text` | Change the title of the conversation, shown in the title of the window and in the list. Without text, the default title (name of the agent and workspace) is used again. The title is saved with the conversation
`/tokens` | Show the number of tokens used since the beginning of the conversation, and the size of the context at the last request
`/help` | Show the list of commands and shortcuts

## Saving conversations

Conversations are saved in files with the extension `.chat.json`, which can be opened again to continue the conversation.

- Automatic save: after each exchange or command, the conversation is saved. Until you save it yourself, it is saved in the conversations directory (see `conversationsDir` in the Configuration section), in a file named after the date, the time and the workspace, for example `2026-11-21_14-32-05_wxNotepad.chat.json`. Nothing is saved before the first successful exchange.
- Ctrl+S: the first time, asks where to save the conversation; then saves it again in the same file without asking. The automatic file is then deleted, and the automatic save continues in the file you chose.
- Ctrl+Shift+S: asks again where to save the conversation. You can also choose Markdown or text: the content of the conversation is then only exported, and can't be opened again.
- `/clear` starts a new conversation, which will be saved in a new file. The previous one stays in its file.

A saved conversation can be opened from the list of conversations, with Ctrl+O in a conversation window, or with Shift+F11 from the main window. It always opens with its own workspace root, whatever the active document. With Ctrl+O, as with Enter in the list, it replaces the conversation of the window if it uses the same agent and the same workspace root, the current conversation staying in its file; otherwise, it opens in a new window. If the conversation is already open in a window, this window is shown instead. If the workspace root doesn't exist anymore, or the agent isn't in the configuration anymore, you are asked to choose another one.

When the file is inside the workspace, the location of the root is also saved relatively to the file: if you move or copy the whole project, its conversations open in the new directory. Consequently, don't move a conversation file alone to another directory of the project.

The conversation is restored as it was: messages, answers, tool calls, errors, outputs of commands, title, model, reasoning level and the totals of `/tokens`. `/undo` and `/retry` work as before. However, permissions given with Allow for this session aren't restored, nor the global variables defined by `run_lua`.

The file contains, in JSON, the messages exactly as they are sent to the server (key `messages`, with the tool calls and their results; the answers of the model are kept with all the fields returned by the server, such as its reasoning, and sent back as they are in the next requests), the system prompt (key `systemPrompt`: computed at the first message, see System prompt and context files below, and reused as is when the conversation is opened again), and what is displayed in the window (key `transcript`). Be careful: it therefore contains everything the agent has read, including the content of files and the output of commands, as well as the system prompt with its variables such as `${env:NAME}` and `${file:path}` already replaced. Think about it before sharing a conversation, or before committing it if `conversationsDir` is inside your project: NGPad never adds anything to git nor to `.gitignore`.
While the agent is working, only the completed exchanges are saved.

## Tools

Tools are what allows the agent to interact with the workspace and the editor.

Tool | Description
-----|-----
`list_files` | List files and directories, optionally recursively and with a file name pattern such as `src/**/*.cpp`
`read_file` | Read a text file, entirely or only some lines
`search_files` | Search a text or a regular expression in all files of the workspace or of a directory, case-insensitively by default
`replace_in_files` | Replace a text or a regular expression in all files of the workspace or of a directory, case-sensitively by default. With a regular expression, `$1` to `$9` in the replacement insert captured groups
`edit_file` | Replace an exact passage of a file by a new text
`write_file` | Create a file, or replace the whole content of an existing file. Missing directories are created
`get_editor_context` | Know which file is active in the editor, the position of the cursor, the selected text, and the other open files
`open_in_editor` | Open a file in the editor, optionally moving the cursor to a line, selecting a passage, or searching a text
`move_file` | Move or rename a file or a directory
`delete_file` | Delete a file or a directory with all its content, by moving it to the trash
`run_command` | Run a command line in the workspace or one of its subdirectories (see below)
`run_lua` | Run Lua code inside the editor, with access to the whole [scripting API](scripting-reference.html) (see below)

Scripts and plugins can add their own tools: see Tools defined by scripts below.

Tools are executed in a separate thread: the editor stays usable while a command or a long search is running. Shift+Escape cancels the work of the agent; a running command is then killed.

### Paths

The agent sees paths relative to the workspace root, with `/` as separator. Files outside of the workspace are designated by absolute paths, still with `/`, for example `C:/MinGW/include/stdio.h` or `//server/share/file.txt`.

Outside of the workspace:

- Reading (`list_files`, `read_file`, `search_files`, `open_in_editor`) is allowed without confirmation in the files and directories listed in `readablePaths` or `writablePaths`. Elsewhere, you are asked first, whatever the permission of the tool.
- Modifying (`edit_file`, `write_file`, `replace_in_files`, `move_file`, `delete_file`), as well as running a command with a working directory outside of the workspace, is allowed according to the permission of the tool in the files and directories listed in `writablePaths`. Elsewhere, the confirmation is always asked, even if the tool is allowed, and it warns you that the file is outside of the workspace.
- `get_editor_context` never tells anything about documents outside of the workspace.

When `readablePaths` or `writablePaths` are given, the agent is told it can use them.
Directories ignored by `list_files`, `search_files` and `replace_in_files` are given by `agent_ignored_dirs` in config.ini (see below). Binary files are ignored by `search_files` and can't be read by `read_file`.
The conversations directory of the agent is also excluded from `list_files`, `search_files` and `replace_in_files`, so that the agent doesn't find its own conversations. If this directory is the workspace root itself or contains it, only the `.chat.json` files are excluded.

### Open files

When a file is open in the editor, `read_file`, `search_files`, `replace_in_files` and `edit_file` work with the content of the editor, including unsaved changes, instead of the file on disk.
Modifications made in an open file aren't saved: you can review them, undo them with Ctrl+Z, and save them yourself.
When a file isn't open, it is read and written directly on disk. Its encoding and line endings are kept. New files are created according to editorconfig, or `default_charset` and `default_line_ending` of config.ini.

When a file is moved or renamed by `move_file`, the corresponding open tabs follow, including their unsaved changes.
When a file is deleted by `delete_file`, the corresponding open tabs are closed without asking to save them. The confirmation tells how many tabs will be closed, and how many of them have unsaved changes which will be lost.

### Commands

`run_command` runs a command line through the shell given by the `shell` setting of the agent, by default `cmd /s /c "${command}"`. The working directory is the workspace root, or one of its subdirectories chosen by the agent.
Note that a command can do anything your user account can do, including accessing files outside of the workspace: always read it before allowing it. Commands which don't need a confirmation can be listed in `allowedCommands` (see the Configuration section).

- The command can't read any input, and no window is shown.
- It is killed, with all the processes it started, when it runs longer than its timeout (`commandTimeout` and `commandMaxTimeout` limits), or when you cancel the work of the agent with Shift+Escape.
- The result starts with the exit code, followed by the standard output and errors. They are read separately, so their relative order may not be exactly kept; add `2>&1` to the `shell` setting if it matters. The output is decoded as UTF-8 if it is valid UTF-8, and otherwise with the OEM code page of the console. When it is too long, its beginning and its end are kept.
- A program started in the background by the command isn't waited for.

### Lua

`run_lua` runs Lua code in the editor, as in the Lua console: if the code is an expression, its value is returned; otherwise it is run as statements, which can end with `return`. The output of `print` is returned to the agent instead of being shown in the console.
The code has access to the whole scripting API, and can therefore do anything a plugin can do. Global variables it defines are kept in an environment of its own: they persist from one call to the next during the conversation, don't affect plugins, and are forgotten when the conversation is cleared.
There is currently no protection against a script which never ends.

### Confirmations

By default, each modification made by `edit_file`, `write_file`, `replace_in_files`, `move_file` or `delete_file` must be confirmed, as well as each command and each Lua script. The `tools` setting can change it (see Tools in the Configuration section). The confirmation tells which file is concerned, and if the modification will be made in the editor or on disk.
For `replace_in_files`, a single confirmation shows the list of modified files with the number of replacements in each of them, and a few examples. For `run_command` and `run_lua`, the command or the code is shown in a text field, which has the focus so that you can read it before answering.

- Allow: the modification is made, and the agent continues.
- Allow for this session: the same, and the agent won't ask again until its window is closed or another conversation is opened in it (clearing the conversation doesn't change it). Each conversation window has its own permissions. What is allowed depends on the confirmation:
  - for a modification in the workspace, every use of the same tool, for example all modifications made by `edit_file`;
  - for a command, all commands starting with the text given in the field below the command, by default the program and its subcommand, for example `git diff`. You can modify it before answering, with the same rules as `allowedCommands` (see the Configuration section): for example, a command containing `&` or `>` still always asks;
  - for a file outside of the workspace, the file or directory given in the field, by default the directory which contains the file. You can modify it before answering, with the same rules as `readablePaths` and `writablePaths`. When the agent wanted to read, reading is allowed; when it wanted to modify, reading and modifying are allowed.
- Always allow: the same as Allow for this session, and the permission is also saved in the entry of the agent in `config/agents.json`: `"tool": "allow"` in `tools`, or the command or path added to `allowedCommands`, `readablePaths` or `writablePaths`. Agents already open with the same configuration only see it once closed and opened again. Saving rewrites the file: its comments are lost, and its previous version is kept in `config/agents.json.bak`.
- Deny: the modification isn't made. The agent is informed of your refusal and continues; it should ask you what to do instead.
- Stop the agent (or Escape): the modification isn't made, and the agent stops immediately, as if the request was cancelled. Modifications allowed before are kept.

Lua scripts and deletions can only be allowed once: each of them is confirmed.
For `delete_file`, `run_command`, `run_lua`, and modifications outside of the workspace, the default button is Deny.
If the agent window is minimized when a confirmation is needed, it is restored first.

### Tools defined by scripts

A script or a plugin can add tools with `app:addAgentTool`. They are used by agents exactly as built-in tools: they appear in the conversation, and the `tools` setting, permissions, confirmations, limits and Shift+Escape apply to them in the same way.

```lua
app:addAgentTool {
  name = "count_words",
  description = "Count the words of a text file of the workspace.",
  parameters = {
    path = { type = "string", description = "Path of the file, relative to the workspace root.", required = true },
  },
  readOnly = true,
  handler = function (args, ctx)
    local file, err = ctx.resolvePath(args.path, "read")
    if not file then return nil, err end
    local text = io.readfile(file)
    local count = 0
    for _ in text:gmatch("%S+") do count = count + 1 end
    return args.path .. " contains " .. count .. " words."
  end,
}
```

Field | Type | Description
-----|-----|-----
name | string | Name of the tool, required: 1 to 64 letters, digits, `_` or `-`. By convention, in English, in snake case, in the form verb\_noun. A built-in tool can't be replaced; adding a tool with the name of a tool already added by a script replaces it
description | string | Description of the tool for the model, required. Write it in English, and explain when the tool should be used: the model only knows the tool through it
parameters | table | Parameters of the tool. Each key is the name of a parameter, and its value a table with `type` (`string` by default, `integer`, `number`, `boolean`, `array` or `object`), `description`, and `required = true` if the parameter is required; other keys, such as `enum` or `items`, are passed as they are. A string alone gives the type. A complete JSON schema can also be given, with `type = "object"` and `properties`. Without parameters, the tool takes none
readOnly | boolean | `true` if the tool has no side effect: its built-in permission is then `allow`, otherwise `ask` (see Tools in the Configuration section). Default: false
confirm | boolean | Whether the user is asked before each call, according to the permission of the tool, with the name of the tool and its arguments. Default: `true`, unless the tool is read-only. Set it to `false` when the handler asks a more precise confirmation itself with `ctx.confirm`
handler | function | Function called with two parameters, the arguments given by the model (a table) and a context `ctx` (see below)

The handler returns the result given to the model: a string, a number or a boolean, or a table, which is converted to JSON. To report an error, return `nil` followed by a message, or raise an error with `error()`: the result then begins with `Error:`, so that the model knows the call failed. When the result is too long, it is cut according to the `maxResultChars` limit.

The context `ctx` contains:

Field | Description
-----|-----
`ctx.root` | Absolute path of the workspace root
`ctx.toolName` | Name of the tool being called
`ctx.resolvePath(path, mode)` | Absolute path of a path given by the model, relative to the workspace root or absolute. `mode` is `"read"` (default) or `"write"`. Outside of the workspace, the same rules as for built-in tools apply (see Paths above): the user may be asked first, and if the access is refused, `nil` and an error message are returned. Always use it before accessing a path given by the model
`ctx.relativePath(path)` | Path as shown to the model: relative to the workspace root, or absolute outside of it, always with `/`
`ctx.confirm(message, details)` | Ask a confirmation to the user, unless the tool is allowed by its permission or for the session. `details` is an optional long text shown in a text field. Returns `true` if allowed. If the user chooses to stop the agent, `false` is returned, and the agent stops once the handler is finished
`ctx.isCancelled()` | `true` when the user has cancelled the work of the agent with Shift+Escape or stopped it: a long handler should then stop as soon as possible

The handler is run in the thread of the tools, as `run_lua`: functions of the scripting API which use documents and the interface are run on the main thread. Don't keep `ctx` after the handler is finished: it can't be used anymore. As for `run_lua`, there is currently no protection against a handler which never ends.

`app:removeAgentTool(name)` removes a tool added by a script. Tools are sent to the model with each request: a tool added or removed is taken into account from the next request, including in conversations already open.

### Web search

A model never searches the web, nor reads web pages, by itself: it can only do it through a tool. There are two ways to give it one:

- Some providers can run web searches on their side, for the model, if you ask it in the request. It is usually configured with `extraBody`, for example `"extraBody": { "plugins": [{ "id": "web" }] }` with OpenRouter, or by choosing a model made for that. Check the documentation of your provider for the exact configuration and its cost. The sources returned by the provider are kept with the answers in the conversation file.
- A tool defined by a script, for example a `fetch_url` tool reading a web page with the WebRequest object of the scripting API, or a search tool using the API of a search engine with your own key.

Be careful: a tool accessing the web can be used to send the content of your files anywhere, if the model is manipulated by a text it has read (a file, a web page...) containing malicious instructions. Leave such tools to `ask` (the default for a tool which isn't read-only), and read the URLs before allowing them.

## Configuration

Agents are configured in the file `config/agents.json`. As for other configuration files, it is searched first in the user configuration directory, and then in the directory of the application.
An example is given in `config/agents.example.json`: copy it to `config/agents.json` and adapt it.

The file contains an array of objects, one per agent. Comments are allowed, but they are lost when you choose Always allow in a confirmation, since the file is then rewritten (see Confirmations above).
Only `name` and `url` are required.

The file can also be an object with two keys: `agents`, the array of agents, and `defaults`, an object giving values common to all agents. Any key of an agent can be given in `defaults`. When an agent gives the same key, its own value is used; when both values are objects, such as `limits` or `headers`, they are merged key by key, the agent still winning.

```json
{
"defaults": { "timeout": 300, "limits": { "readMaxLines": 300 } },
"agents": [
{ "name": "Local agent", "url": "http://localhost:1234/v1/" },
{ "name": "Other agent", "url": "http://localhost:5678/v1/", "limits": { "listMaxEntries": 100 } }
]
}
```

Here, both agents have a timeout of 300 seconds and read at most 300 lines; the second one also lists at most 100 entries.

`allowedCommands`, `readablePaths`, `writablePaths` and `contextFiles` are an exception: the items given in `defaults` and those of the agent are added together.

In any string value, including in `headers`, `extraBody` and `defaults`, the following variables are replaced when the configuration is read:

Variable | Replaced by
-----|-----
`${env:NAME}` | The value of the environment variable `NAME`. It is an error if it isn't defined
`${file:path}` | The whole content of the file, read as UTF-8, without its final line ends. A relative path is relative to the directory containing `agents.json`. It is an error if the file can't be read

For example, `"headers": { "Authorization": "Bearer ${file:openrouter.key}" }` keeps the API key out of `agents.json`, and `"systemPrompt": "${file:prompt.md}"` allows long instructions written in a file of their own.
The replacement is made on values already read from the JSON: the content of a variable can contain quotes, backslashes or new lines without any escaping, and is never interpreted again (a file containing `${env:X}` stays as it is). Other `${...}` are kept, as `${command}` in `shell` and `${effort}` in `extraBody`, which are replaced later.

The following variables are replaced when a conversation is created: in `headers` and `extraBody` when the conversation window is opened, and in `systemPrompt` at the first message (see System prompt and context files below).

Variable | Replaced by
-----|-----
`${date}` | The current date, in the format `2026-11-28`
`${date:format}` | The current date in the given format, for example `${date:%d.%m.%Y}`. See the documentation of `strftime` for the possible codes
`${lang}` | The language of the user interface, for example `fr` or `fr-CH`
`${os}` | The name and version of the operating system, for example `Windows 10 (build 19045), 64-bit edition`. It helps the model to write commands for the right system
`${root}` | The absolute path of the workspace root, with `/` as separator

Key | Value type | Default value | Description
-----|-----|-----|-----
name | string | | Name of the agent, shown in the window title and when choosing an agent. Conversations are attached to it: if you change it, the previous ones are no longer in the list of conversations
url | string | | Base URL of the API, for example `http://localhost:1234/v1/`. Requests are sent to `chat/completions` and `models` relatively to this URL
api | string | openai-chat | Format of the API. Only `openai-chat` is currently supported
model | string | | Model to use at the start of the conversation. It can be changed later with Ctrl+M or `/model`
headers | object | | Additional HTTP headers sent with each request, typically for authentication, for example `{"Authorization": "Bearer your-api-key"}`
systemPrompt | string | | Instructions given to the model at the beginning of the conversation
temperature | number | | Sampling temperature. When not specified, the default of the server is used
maxTokens | integer | | Maximum number of tokens of an answer. When not specified, the default of the server is used
timeout | integer | 600 | Maximum time to wait for an answer, in seconds. Local models can be very slow. With `stream`, it is the maximum time without receiving anything
stream | boolean | true | Show the answers while the model is writing them. With `false`, they are shown once complete (see Streaming below)
tools | array or object | all tools | Tools the agent can use, and their permissions (see below)
allowedCommands | array | | Commands `run_command` can run without confirmation (see below)
readablePaths | array | | Files and directories outside of the workspace the agent can read without asking (see below)
writablePaths | array | | Files and directories outside of the workspace the agent can read and modify as in the workspace (see below)
contextFiles | array | | Files of the workspace added to the system prompt when they exist, for example `["AGENTS.md"]` (see below)
shell | string | cmd /s /c "${command}" | Command line used by `run_command`. `${command}` is replaced by the command given by the agent; without `${command}`, the command is added at the end. It can also be used to run commands through a program filtering their output, for example to reduce the number of tokens
maxToolIterations | integer | 15 | Maximum number of successive tool call rounds for a single message. When exceeded, the agent stops with an error
limits | object | | Limits on the size of tool results (see below)
extraBody | object | | Additional parameters added as is to the body of each request, for parameters specific to a server or a model. `${effort}` is replaced by the current reasoning level (see below)
modelCacheHours | number | 24 | How long the list of models given by the server is kept, in hours. `0` means that the server is asked each time. The list is shared by the agents which have the same `url`, and saved in the file `agent-models.json` of the local user directory, without the headers
effort | string | | Reasoning level at the start of the conversation: `none`, `minimal`, `low`, `medium`, `high`, `xhigh` or `max`. It is ignored if the model doesn't have this level. It can be changed later with the Effort button or `/effort`
conversationsDir | string | | Directory where conversations are saved automatically, also proposed when saving or opening a conversation. By default, the `conversations` directory next to the `config` directory containing `agents.json`: in the user configuration directory, or in the directory of the application. A relative path is relative to the workspace root: `.` is the workspace root itself, `.agents` its subdirectory `.agents`. Missing directories are created. It can be given in `defaults` for all agents; an agent goes back to the default directory with an empty string

### System prompt and context files

The system prompt is made of `systemPrompt`, where the variables above are replaced, followed, when the agent has tools, by a sentence telling the model the name of the workspace and the paths it can use, and then by the content of the files of `contextFiles`.

`contextFiles` lists files containing instructions for the project, such as `AGENTS.md` or `CLAUDE.md`, with paths relative to the workspace root. Each file which exists is added to the system prompt, after a line `Contents of AGENTS.md:`; files which don't exist are ignored without error. If a file is open in the editor, its content in the editor is used. Each file is cut at the `contextFileMaxChars` limit.
Contrary to `${file:...}`, these files are read in the workspace: a project can therefore give instructions to the model, but never change the configuration of the agent.

The system prompt is computed once, when the first message of the conversation is sent: changing the configuration or a context file afterwards doesn't change it. It is saved with the conversation, and reused as is when the conversation is opened again. `/clear` starts a new conversation, whose system prompt will be computed again.

### Tools

`tools` tells which tools the agent can use, and whether you have to confirm what they do. A permission is one of:

Permission | Meaning
-----|-----
`allow` | The tool is used without confirmation
`ask` | Each use of the tool must be confirmed (see Confirmations above)
`deny` | The tool isn't available
`default` | The built-in permission of the tool: `allow` for tools without side effects (`list_files`, `read_file`, `search_files`, `get_editor_context`, `open_in_editor`, and tools defined by scripts with `readOnly = true`), `ask` for all the others

`tools` can be given in three ways:

- Not specified: all tools are available, with their built-in permission.
- An array of tool names: only these tools are available, with their built-in permission. For example, `"tools": ["list_files", "read_file", "search_files", "get_editor_context"]` gives a read-only agent. An empty array disables all tools: the agent can then only answer your messages.
- An object giving the permission of each tool, for example `"tools": { "*": "ask", "edit_file": "allow", "run_lua": "deny" }`. The key `"*"` stands for all tools which aren't listed. Without `"*"`, tools which aren't listed aren't available.

Two exceptions apply to `"*"`:

- It never changes the permission of tools without side effects: they stay allowed. So `"tools": { "*": "deny" }` gives a read-only agent. To make them ask or deny, list them explicitly.
- It never allows `run_command` and `run_lua` without confirmation, since commands and Lua scripts can do absolutely anything your user account can do. With `"*": "allow"`, they still ask. Only `"run_command": "allow"` or `"run_lua": "allow"`, given explicitly, removes their confirmation: do it only if you fully trust the model, or if the editor runs in an isolated environment such as a virtual machine.

Small models often work better with a few tools. Tools which aren't available are never sent to the model, and are refused if the model tries to call them anyway.

### Allowed commands

`allowedCommands` is a list of commands which `run_command` can run without asking you, for example `"allowedCommands": ["git status", "git diff", "git log", "make *"]`. Other commands still need a confirmation, unless `run_command` is explicitly set to `allow` in `tools`. If `run_command` is denied, the list has no effect.

- `*` stands for any sequence of characters, spaces included, and `?` for any single character. Case is ignored.
- A pattern only has to match the beginning of the command, up to a space: `git status` allows `git status` and `git status -s`, but not `git statusx`. `make *` allows `make all` or `make clean install`, but not `make` alone: add `make` too if needed.
- A command containing one of the characters `& | < > ^ % ; $` or a backquote is never allowed automatically, even if it matches, because these characters can chain another command, redirect the output into a file, or expand variables: `git status & del /s /q *` always asks.

Keep in mind that a command can do much more than it seems with some of its options, for example writing a file. Only list commands whose options you know, and prefer precise patterns.

### Paths outside of the workspace

`readablePaths` and `writablePaths` list files and directories outside of the workspace, for example `"readablePaths": ["C:/MinGW/include/"], "writablePaths": ["../shared/"]`. See Paths in the Tools section for what they allow. A path in `writablePaths` can also be read.

- A path without wildcard designates a file, or a directory with all its content. A final `/` is optional.
- `*` stands for any part of a file or directory name, `**` for any sequence of directories, and `?` for any single character: `C:/projects/*/include/**` designates the content of the `include` directory of every project.
- Relative paths are relative to the workspace root: `../shared/` designates the directory `shared` next to the workspace.
- `/` and `\` can both be used. Case is ignored.

### Reasoning level

By default, no reasoning level is sent: the server chooses. As soon as you choose a level (`effort` key, Effort button or `/effort`), it is sent in the format of OpenRouter, `"reasoning": { "effort": "high" }`, added to the other settings of `reasoning` in `extraBody` if there are some.

The levels which can be chosen are those the server announces for the current model in its list of models. If it only tells that the model accepts the parameter `reasoning_effort`, they are `low`, `medium` and `high`. Otherwise, the level can't be chosen, and isn't sent.

Many servers, such as local servers or the OpenAI API, tell nothing about their models. In this case, write `${effort}` in `extraBody`, where your server expects the level: all levels can then be chosen, but the server may refuse some of them. For example, with the OpenAI API and servers following it:

```json
"effort": "medium",
"extraBody": { "reasoning_effort": "${effort}" }
```

When `${effort}` is used, the level is only sent there. When no level is chosen, a value which is only `${effort}` is removed with its key.

The reasoning of the model is kept in the conversation and sent back to the server with the next requests, as some models require.

### Streaming

With `stream`, the server sends the answer piece by piece. If a server ignores this parameter and sends the answer at once, it works too. If a server gives errors or strange answers, try `"stream": false`.

To know the number of tokens, the parameter `"stream_options": { "include_usage": true }` is added to the request. If your server refuses it, remove it with `"extraBody": { "stream_options": null }`; the number of tokens may then be unknown.

### Limits

Key | Default value | Description
-----|-----|-----
readMaxLines | 500 | Maximum number of lines returned by `read_file`, and of selected lines returned by `get_editor_context`
listMaxEntries | 500 | Maximum number of entries returned by `list_files`
searchMaxResults | 100 | Maximum number of matches returned by `search_files`
searchMaxLineLength | 200 | Matching lines longer than this number of characters are cut in `search_files` results
maxResultChars | 50000 | Maximum size of any tool result, in bytes
commandTimeout | 60 | Time in seconds after which a command run by `run_command` is killed, when the agent doesn't give another timeout
commandMaxTimeout | 600 | Maximum timeout the agent can give to `run_command`, in seconds
contextFileMaxChars | 20000 | Maximum size of each file of `contextFiles` added to the system prompt, in bytes
attachmentMaxBytes | 20000000 | Maximum size of each file attached to a message, in bytes. A larger file is refused

When a limit on the results of tools is reached, the result tells the agent how to get the rest, for example by reading the next lines or by using a more specific pattern.

### Example

```json
[
{
"name": "Local agent",
"url": "http://localhost:1234/v1/",
"model": "mistralai/ministral-3-3b",
"systemPrompt": "You are a text edition and coding agent. Don't guess the content of a file before reading it. Reply concisely to the user in his language.",
"temperature": 0.2,
"tools": { "*": "ask", "edit_file": "allow", "write_file": "allow" },
"allowedCommands": ["git status", "git diff", "git log"],
"limits": { "readMaxLines": 300 }
},
{
"name": "Online read-only agent",
"url": "https://api.example.com/v1/",
"model": "some-model",
"headers": { "Authorization": "Bearer your-api-key" },
"tools": ["list_files", "read_file", "search_files", "get_editor_context", "open_in_editor"]
}
]
```

### Directives in config.ini

Key | Value type | Default value | Description
-----|-----|-----|-----
agent_ignored_dirs | string | .git, .svn, .hg, node_modules, obj, objd, \_\_pycache\_\_ | Comma-separated list of directory names ignored by `list_files`, `search_files` and `replace_in_files`
agent_date_format | string | %x %H:%M | Format of the date and time shown in the title of each message, for example `%d.%m.%Y %H:%M`; empty to show none, except in the list of conversations, which then uses the default format. See the documentation of `strftime` for the possible codes
workspace_file_list_exclude_exts | string | | Files with these extensions are ignored by `search_files`, unless they are open or explicitly designated
