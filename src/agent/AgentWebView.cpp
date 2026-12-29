#include "AgentWebView.hpp"
#include "AgentTranscript.hpp"
#include "AgentMarkdown.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include "../common/stringUtils.hpp"
#include <wx/webview.h>
#include <wx/dynlib.h>
#include <wx/settings.h>
#include <wx/uri.h>

using json = nlohmann::json;

// Each entry of the journal is a child of #messages, so its number is its position.
// Nothing must scroll except the page itself, as Edge makes scrollable elements reachable by Tab.
static const char* PAGE = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>%TITLE%</title>
<style>
html { color-scheme: %SCHEME%; }
body { font-family: sans-serif; margin: 1em; overflow-wrap: break-word; }
h1 { font-size: 1.2em; margin: 1em 0 0.3em 0; }
h2, h3, h4, h5, h6 { font-size: 1em; }
pre, .text { white-space: pre-wrap; }
pre { padding: 0.5em; border: 1px solid #888; }
table { border-collapse: collapse; } td, th { border: 1px solid #888; padding: 0.3em; }
img { max-width: 100%; }
button { user-select: none; }
.tool, .stats { font-size: 0.9em; opacity: 0.8; }
</style></head>
<body><div id="messages"></div>
<script>
(function () {
var messages = document.getElementById('messages'), shortcuts = [];
function post (message) { window.chrome.webview.postMessage(JSON.stringify(message)); }

// Child of #messages containing the given node, null if there is none
function entryOf (node) {
while (node && node.parentNode!=messages) node = node.parentNode;
return node;
}
function indexOf (entry) { return Array.prototype.indexOf.call(messages.children, entry); }
function linkOf (node) {
while (node && !(node.tagName=='A' && node.hasAttribute('href'))) node = node.parentNode;
return node;
}
// Where the user is reading, as far as it can be known; null if unknown
function reference () {
if (entryOf(document.activeElement)) return document.activeElement;
var node = window.getSelection().anchorNode;
return entryOf(node)? node : null;
}
// The closest element before or after the reference
function closest (list, forward) {
var ref = reference(), i;
if (forward) {
for (i=0; i<list.length; i++) if (!ref || ref.compareDocumentPosition(list[i]) & Node.DOCUMENT_POSITION_FOLLOWING) return list[i];
}
else for (i=list.length -1; i>=0; i--) if (ref && ref.compareDocumentPosition(list[i]) & Node.DOCUMENT_POSITION_PRECEDING) return list[i];
return null;
}
function scrollToEnd () { window.scrollTo(0, document.documentElement.scrollHeight); }

window.ngpad = {
setShortcuts: function (list) { shortcuts = list; },
add: function (kind, html) {
var root = document.documentElement, atEnd = root.scrollHeight - root.scrollTop - root.clientHeight < 50;
var div = document.createElement('div');
div.className = 'entry';
div.innerHTML = html;
messages.appendChild(div);
if (kind!='prompt' && !atEnd) return;
if (kind=='answer') div.scrollIntoView(true);
else scrollToEnd();
},
replaceAll: function (list) {
var fragment = document.createDocumentFragment();
for (var i=0; i<list.length; i++) {
var div = document.createElement('div');
div.className = 'entry';
div.innerHTML = list[i];
fragment.appendChild(div);
}
messages.textContent = '';
messages.appendChild(fragment);
scrollToEnd();
},
truncate: function (index) {
while (messages.children.length>index) messages.removeChild(messages.lastChild);
},
selectAll: function () { window.getSelection().selectAllChildren(messages); }
};

document.addEventListener('keydown', function (e) {
var flags = (e.altKey? 1 : 0) | (e.ctrlKey? 2 : 0) | (e.shiftKey? 4 : 0), message = null;
for (var i=0; i<shortcuts.length; i++) {
if (shortcuts[i][0]==flags && shortcuts[i][1]==e.keyCode) message = { command: 'shortcut', id: shortcuts[i][2] };
}
if (!message && e.keyCode==9 && !e.ctrlKey && !e.altKey && !closest(messages.querySelectorAll('a[href], button'), !e.shiftKey)) message = { command: 'leave', forward: !e.shiftKey };
if (!message) return;
e.preventDefault();
post(message);
}, true);

// The page itself never navigates
function onClick (e) {
var link = linkOf(e.target);
if (e.target.tagName=='BUTTON' && !e.button) post({ command: 'copy', entry: indexOf(entryOf(e.target)) });
if (!link || e.button>1) return;
e.preventDefault();
post({ command: 'link', url: link.getAttribute('href'), text: link.textContent });
}
document.addEventListener('click', onClick);
document.addEventListener('auxclick', onClick);
document.addEventListener('dragover', function (e) { e.preventDefault(); });
document.addEventListener('drop', function (e) { e.preventDefault(); });

document.addEventListener('contextmenu', function (e) {
e.preventDefault();
// Only a real click tells which entry is concerned
var entry = e.button==2? entryOf(e.target) : null, scale = window.devicePixelRatio || 1;
post({
command: 'menu', selection: window.getSelection().toString(),
entry: indexOf(entry),
x: Math.round(e.clientX * scale), y: Math.round(e.clientY * scale)
});
});
window.addEventListener('focus', function () { post({ command: 'focus' }); });
post({ command: 'ready' });
})();
</script></body></html>)HTML";

static wxString ToScript (const json& value) {
// Only ASCII characters, so that nothing has a special meaning in JavaScript
return U(value.dump(-1, ' ', true, json::error_handler_t::replace));
}

// In a page, the code of a key is the one of Windows
static int ToPageKey (int key) {
return key>=WXK_F1 && key<=WXK_F24? key - WXK_F1 + 0x70 : key; // Letters, digits and Escape are the same
}

static std::string ToHtml (const json& entry) {
std::string kind = entry.value("kind", ""), text = entry.value("text", ""), stats = entry.value("stats", "");
std::string html;
wxString title = AgentTranscript::GetTitle(entry);
if (!title.empty()) html += "<h1>" + EscapeHtml(U(title)) + "</h1>\n";
if (kind=="answer") html += MarkdownToHtml(text);
else html += "<div class=\"" + std::string(kind=="tool"? "text tool" : "text") + "\">" + EscapeHtml(trim_copy(text)) + "</div>\n";
if (!stats.empty()) html += "<p class=\"stats\">" + EscapeHtml(stats) + "</p>\n";
if (kind=="answer") html += "<p><button>" + EscapeHtml(GetTranslation("AgentCopyButton")) + "</button></p>\n";
return html;
}

bool AgentWebView::IsAvailable () {
// Loaded by full path from its own directory; wxWidgets then finds the module already in memory. Never freed.
static wxDynamicLibrary loader;
if (!loader.IsLoaded()) {
wxLogNull logNull;
loader.Load(wxGetApp().GetAppDir() + "/webview2/WebView2Loader.dll", wxDL_VERBATIM);
}
return wxWebView::IsBackendAvailable(wxWebViewBackendEdge);
}

AgentWebView::AgentWebView (wxWindow* parent, AgentWebViewListener* listener0):
listener(listener0)
{
webview = wxWebView::New(parent, wxID_ANY, "about:blank", wxDefaultPosition, wxDefaultSize, wxWebViewBackendEdge);
webview->EnableContextMenu(false);
// Copy and select all still work
webview->EnableBrowserAcceleratorKeys(false);
webview->AddScriptMessageHandler("wx");
webview->Bind(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED, [this](wxWebViewEvent& e){
json message = json::parse(U(e.GetString()), nullptr, false);
// Scripts and dialogs can't be run from here
if (message.is_object()) webview->CallAfter([this, message](){ OnMessage(message); });
});
webview->Bind(wxEVT_WEBVIEW_SCRIPT_RESULT, [](wxWebViewEvent& e){
if (e.IsError()) println("Agent page: {}", U(e.GetString()));
});
// Once the page is loaded, going elsewhere would lose the conversation shown
webview->Bind(wxEVT_WEBVIEW_NAVIGATING, [this](wxWebViewEvent& e){ if (ready) e.Veto(); });
webview->Bind(wxEVT_WEBVIEW_NEWWINDOW, [](wxWebViewEvent& e){ e.Veto(); });
std::string page = PAGE;
replace_all(page, "%TITLE%", EscapeHtml(GetTranslation("AgentConversationPage")));
replace_all(page, "%SCHEME%", wxSystemSettings::GetAppearance().IsDark()? "dark" : "light");
webview->SetPage(U(page), "about:blank");
}

AgentWebView::~AgentWebView () {
// Now rather than with its parent, as its events use this object
webview->Destroy();
}

wxWindow* AgentWebView::GetWindow () const {
return webview;
}

void AgentWebView::Run (const wxString& script) {
if (ready) webview->RunScriptAsync(script);
else queue.push_back(script);
}

void AgentWebView::OnMessage (const json& message) {
std::string command = message.value("command", "");
if (command=="ready") {
ready = true;
for (auto& script: queue) webview->RunScriptAsync(script);
queue.clear();
}
else if (command=="shortcut") listener->OnPageShortcut(message.value("id", 0));
else if (command=="leave") listener->OnPageLeave(message.value("forward", true));
else if (command=="focus") listener->OnPageFocus();
else if (command=="copy") listener->OnPageCopy(message.value("entry", 0));
else if (command=="link") OpenLink(U(message.value("url", "")), U(message.value("text", "")));
else if (command=="menu") {
int entry = message.value("entry", -1);
wxSize size = webview->GetClientSize();
wxPoint pos(wxClip(message.value("x", 0), 0, size.x), wxClip(message.value("y", 0), 0, size.y));
listener->OnPageMenu(entry<0? AgentTranscript::NONE : entry, U(message.value("selection", "")), pos);
}}

void AgentWebView::OpenLink (const wxString& address, const wxString& text) {
wxString url = address, unescaped = wxURI::Unescape(address);
for (auto prefix: { "", "http://", "mailto:" }) {
if (url!=prefix+text && unescaped!=prefix+text) continue;
// The address was written as is in a sentence: the punctuation following it isn't a part of it
while (!url.empty() && wxString(".,;:!?").find(url.Last())!=wxString::npos) url.RemoveLast();
break;
}
// Relative addresses and anchors lead nowhere
if (wxURI(url).GetScheme().size()<2) wxBell();
else wxLaunchDefaultBrowser(url);
}

void AgentWebView::SetShortcuts (const std::vector<wxAcceleratorEntry>& shortcuts) {
json list = json::array();
for (auto& s: shortcuts) list.push_back({ s.GetFlags(), ToPageKey(s.GetKeyCode()), s.GetCommand() });
Run("ngpad.setShortcuts(" + ToScript(list) + ");");
}

void AgentWebView::ShowEntry (const json& entry) {
Run("ngpad.add(" + ToScript(entry.value("kind", "")) + ", " + ToScript(ToHtml(entry)) + ");");
}

void AgentWebView::ShowTranscript (const json& entries) {
json list = json::array();
for (auto& entry: entries) list.push_back(ToHtml(entry));
Run("ngpad.replaceAll(" + ToScript(list) + ");");
}

void AgentWebView::TruncateFrom (size_t index) {
Run(wxString("ngpad.truncate(") << index << ");");
}

void AgentWebView::Reset () {
TruncateFrom(0);
}

bool AgentWebView::HasFocus () const {
auto focus = wxWindow::FindFocus();
return focus && (focus==webview || webview->IsDescendant(focus));
}

void AgentWebView::Focus () {
bool already = webview->HasFocus();
webview->SetFocus();
// The page only takes the focus when the host window receives this event, which doesn't happen if it had the focus already
if (already) {
wxFocusEvent e(wxEVT_SET_FOCUS, webview->GetId());
webview->GetEventHandler()->ProcessEvent(e);
}}

void AgentWebView::SelectAll () {
Run("ngpad.selectAll();");
}
