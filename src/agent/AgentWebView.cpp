#include "AgentWebView.hpp"
#include "AgentTranscript.hpp"
#include "AgentMarkdown.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include "../common/stringUtils.hpp"
#include "../common/WebViewDialog.hpp"
#include <wx/webview.h>
#include <wx/settings.h>
#include <wx/uiaction.h>
#include <wx/uri.h>

using json = nlohmann::json;

// Each entry of the journal is a child of #messages, so its number is its position.
// The script must stay compatible with IE 11: only ECMAScript 5.
// Nothing must scroll except the page itself, as Edge makes scrollable elements reachable by Tab.
static const char* PAGE = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>%TITLE%</title>
<style>
html { color-scheme: %SCHEME%; }
body { font-family: sans-serif; margin: 1em; word-wrap: break-word; overflow-wrap: break-word; }
h1 { font-size: 1.2em; margin: 1em 0 0.3em 0; }
h2, h3, h4, h5, h6 { font-size: 1em; }
pre, .text { white-space: pre-wrap; }
pre { padding: 0.5em; border: 1px solid #888; }
table { border-collapse: collapse; } td, th { border: 1px solid #888; padding: 0.3em; }
img { max-width: 100%; }
button { -ms-user-select: none; user-select: none; }
.tool, .stats { font-size: 0.9em; opacity: 0.8; }
%STYLE%
</style></head>
<body><div id="messages"></div>
<script>
(function () {
var messages = document.getElementById('messages'), shortcuts = [], outbox = [], live = null;
function post (message) {
if (window.chrome && window.chrome.webview) window.chrome.webview.postMessage(JSON.stringify(message));
else {
// IE has no messages: they are kept here, and a navigation, always refused, tells that there are some to take.
// Even if several navigations started at the same time are reduced to one, nothing is lost.
outbox.push(message);
location.href = 'ngpad:message';
}}

// Child of #messages containing the given node, null if there is none
function entryOf (node) {
while (node && node.parentNode!=messages) node = node.parentNode;
return node;
}
// In a closed reasoning block, except its title
function isHidden (node) {
for (var parent = node.parentNode; parent && parent!=messages; node = parent, parent = node.parentNode) {
if (parent.hidden || (parent.tagName=='DETAILS' && !parent.open && node.tagName!='SUMMARY')) return true;
}
return false;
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
function closestLink (forward) {
return closest(Array.prototype.filter.call(messages.querySelectorAll('a[href], button, summary'), function (node) { return !isHidden(node); }), forward);
}
function isAtEnd () {
var root = document.documentElement;
return root.scrollHeight - root.scrollTop - root.clientHeight < 50;
}
function createEntry (html) {
var div = document.createElement('div');
div.className = 'entry';
div.innerHTML = html;
return div;
}
// Make the content of target the same as the one of source. What doesn't change isn't touched, and a text which becomes longer
// is only completed, so that the reading position and the selection are kept.
function sync (target, source) {
var old = target.firstChild, node = source.firstChild;
while (node) {
var next = node.nextSibling, oldNext = old && old.nextSibling;
if (!old) target.appendChild(node);
else if (old.nodeType==3 && node.nodeType==3) {
if (node.data.length>old.data.length && node.data.substring(0, old.data.length)==old.data) old.appendData(node.data.substring(old.data.length));
else if (old.data!=node.data) old.data = node.data;
}
else if (old.nodeType==1 && node.nodeType==1 && old.cloneNode(false).outerHTML==node.cloneNode(false).outerHTML) sync(old, node);
else target.replaceChild(node, old);
old = oldNext;
node = next;
}
while (old) {
var following = old.nextSibling;
target.removeChild(old);
old = following;
}}
function scrollToEnd () { window.scrollTo(0, document.documentElement.scrollHeight); }

window.ngpad = {
setShortcuts: function (list) { shortcuts = list; },
add: function (kind, html) {
if (live && (kind=='answer' || kind=='step' || kind=='partial')) {
sync(live, createEntry(html));
live = null;
return;
}
if (live) messages.removeChild(live);
live = null;
var atEnd = isAtEnd(), div = createEntry(html);
messages.appendChild(div);
if (kind!='prompt' && !atEnd) return;
if (kind=='answer') div.scrollIntoView(true);
else scrollToEnd();
},
// Answer being received
update: function (html) {
var div = createEntry(html);
if (live) {
sync(live, div);
return;
}
var atEnd = isAtEnd();
live = div;
messages.appendChild(div);
// Its beginning stays visible while the rest is added below
if (atEnd) div.scrollIntoView(true);
},
replaceAll: function (list) {
var fragment = document.createDocumentFragment();
for (var i=0; i<list.length; i++) fragment.appendChild(createEntry(list[i]));
messages.textContent = '';
live = null;
messages.appendChild(fragment);
scrollToEnd();
},
truncate: function (index) {
while (messages.children.length>index) messages.removeChild(messages.lastChild);
live = null;
},
selectAll: function () { window.getSelection().selectAllChildren(messages); },
tab: function (forward) {
var link = closestLink(forward);
if (link) link.focus();
else post({ command: 'leave', forward: forward });
},
takeMessages: function () {
var list = JSON.stringify(outbox);
outbox = [];
return list;
},
// Tells if a click at this position does nothing
isBlank: function (x, y) {
var node = document.elementFromPoint(x, y);
return !linkOf(node) && !(node && node.tagName=='BUTTON');
}
};

document.addEventListener('keydown', function (e) {
var flags = (e.altKey? 1 : 0) | (e.ctrlKey? 2 : 0) | (e.shiftKey? 4 : 0), message = null;
for (var i=0; i<shortcuts.length; i++) {
if (shortcuts[i][0]==flags && shortcuts[i][1]==e.keyCode) message = { command: 'shortcut', id: shortcuts[i][2] };
}
if (!message && e.keyCode==9 && !e.ctrlKey && !e.altKey && !closestLink(!e.shiftKey)) message = { command: 'leave', forward: !e.shiftKey };
if (!message) return;
e.preventDefault();
post(message);
}, true);

// The page itself never navigates
function onClick (e) {
var link = linkOf(e.target);
if (e.target.className=='toggle' && !e.button) {
var open = e.target.getAttribute('aria-expanded')!='true';
e.target.setAttribute('aria-expanded', open? 'true' : 'false');
e.target.parentNode.nextElementSibling.hidden = !open;
return;
}
if (e.target.tagName=='BUTTON' && !e.button) post({ command: 'copy', entry: indexOf(entryOf(e.target)) });
if (!link || e.button>1) return;
e.preventDefault();
post({ command: 'link', url: link.getAttribute('href'), text: link.textContent });
}
document.addEventListener('click', function (e) { if (!e.button) onClick(e); });
// Middle click. IE has no auxclick, and starts scrolling when the button is pressed.
document.addEventListener('onauxclick' in document? 'auxclick' : 'mousedown', function (e) { if (e.button==1) onClick(e); });
document.addEventListener('dragover', function (e) { e.preventDefault(); });
document.addEventListener('drop', function (e) { e.preventDefault(); });

document.addEventListener('contextmenu', function (e) {
e.preventDefault();
// Only a real click tells which entry is concerned. From the keyboard, the button is 0 in Edge, and the position in IE.
var entry = e.button==2 && (e.clientX || e.clientY)? entryOf(e.target) : null, scale = window.devicePixelRatio || 1;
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

// Closed at first. IE doesn't know details.
static std::string ReasoningToHtml (const std::string& reasoning, bool edge) {
std::string title = EscapeHtml(GetTranslation("AgentReasoning")), html = MarkdownToHtml(reasoning);
if (edge) return "<details><summary>" + title + "</summary>\n" + html + "</details>\n";
return "<p><button class=\"toggle\" aria-expanded=\"false\">" + title + "</button></p>\n<div hidden>" + html + "</div>\n";
}

static std::string ToHtml (const json& entry, bool edge, bool copyButton = true) {
std::string kind = entry.value("kind", ""), text = entry.value("text", ""), stats = entry.value("stats", "");
std::string html;
wxString title = AgentTranscript::GetTitle(entry);
if (!title.empty()) html += "<h1>" + EscapeHtml(U(title)) + "</h1>\n";
if (AgentTranscript::IsWrittenByModel(kind)) {
// The three parts are always there, so that an answer being received can be completed without replacing the text already read
std::string reasoning = entry.value("reasoning", "");
html += "<div>" + (reasoning.empty()? "" : ReasoningToHtml(reasoning, edge)) + "</div>\n<div>" + MarkdownToHtml(text) + "</div>\n<div>";
if (!stats.empty()) html += "<p class=\"stats\">" + EscapeHtml(stats) + "</p>\n";
if (copyButton && kind!="step") html += "<p><button>" + EscapeHtml(GetTranslation("AgentCopyButton")) + "</button></p>\n";
return html + "</div>\n";
}
html += "<div class=\"" + std::string(kind=="tool"? "text tool" : "text") + "\">" + EscapeHtml(trim_copy(text)) + "</div>\n";
wxString attachments = AgentTranscript::GetAttachmentLine(entry);
if (!attachments.empty()) html += "<p class=\"stats\">" + EscapeHtml(U(attachments)) + "</p>\n";
return html;
}

AgentWebView::AgentWebView (wxWindow* parent, AgentWebViewListener* listener0):
listener(listener0),
edge(WebViewDialog::IsEdgeAvailable())
{
if (!edge) WebViewDialog::initialize();
webview = wxWebView::New(parent, wxID_ANY, "about:blank", wxDefaultPosition, wxDefaultSize, edge? wxWebViewBackendEdge : wxWebViewBackendIE);
webview->EnableContextMenu(false);
if (edge) {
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
}
else InitIE();
webview->Bind(wxEVT_WEBVIEW_NAVIGATING, [this](wxWebViewEvent& e){
bool message = !edge && e.GetURL().StartsWith("ngpad:");
if (message) webview->CallAfter([this](){ ReadMessages(); });
// Once the page is loaded, going elsewhere would lose the conversation shown
if (message || ready) e.Veto();
});
webview->Bind(wxEVT_WEBVIEW_NEWWINDOW, [](wxWebViewEvent& e){ e.Veto(); });
std::string page = PAGE;
replace_all(page, "%TITLE%", EscapeHtml(GetTranslation("AgentConversationPage")));
bool dark = wxSystemSettings::GetAppearance().IsDark();
replace_all(page, "%SCHEME%", dark? "dark" : "light");
// IE doesn't know color-scheme
replace_all(page, "%STYLE%", dark && !edge? "html { background: #1e1e1e; color: #ddd; } a { color: #8ab4f8; }" : "");
webview->SetPage(U(page), "about:blank");
// wxWidgets leaves the document open, so that it would be loading forever
if (!edge) Execute("document.close();");
}

void AgentWebView::InitIE () {
// Here before IE and the accelerators of the window, so that a shortcut is never executed twice.
// IE keeps some of them for itself, for example Ctrl+O.
webview->Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e){
for (auto& s: shortcuts) {
if (s.GetKeyCode()!=e.GetKeyCode() || s.GetFlags()!=e.GetModifiers()) continue;
int id = s.GetCommand();
webview->CallAfter([this, id](){ listener->OnPageShortcut(id); });
return;
}
// The page isn't told about Tab, which would leave it without going through its links
if (e.GetKeyCode()==WXK_TAB && !(e.GetModifiers()&~wxMOD_SHIFT)) Run(wxString("ngpad.tab(") + (e.ShiftDown()? "false" : "true") + ");");
// IE would also select the source of the script
else if (e.GetKeyCode()=='A' && e.GetModifiers()==wxMOD_CONTROL) SelectAll();
else e.Skip();
});
// Tab, or the window becoming active again: wxWidgets only gives the focus to its own windows
auto onFocus = [this](wxFocusEvent& e){
e.Skip();
webview->CallAfter([this](){ if (HasFocus()) FocusPage(); });
};
webview->Bind(wxEVT_SET_FOCUS, onFocus);
for (auto child: webview->GetChildren()) child->Bind(wxEVT_SET_FOCUS, onFocus);
}

void AgentWebView::ReadMessages () {
wxString result;
if (!Execute("ngpad.takeMessages()", &result)) return;
json messages = json::parse(U(result), nullptr, false);
if (messages.is_array()) for (auto& message: messages) webview->CallAfter([this, message](){ OnMessage(message); });
}

// Window of the page itself, created by IE and unknown to wxWidgets
static HWND FindPageWindow (wxWindow* webview) {
HWND page = nullptr;
EnumChildWindows((HWND)webview->GetHandle(), [](HWND hwnd, LPARAM result)->BOOL {
wchar_t name[64] = L"";
GetClassNameW(hwnd, name, 64);
if (wcscmp(name, L"Internet Explorer_Server")) return TRUE;
*reinterpret_cast<HWND*>(result) = hwnd;
return FALSE;
}, reinterpret_cast<LPARAM>(&page));
return page;
}

void AgentWebView::FocusPage () {
HWND page = FindPageWindow(webview);
if (page && ::GetFocus()!=page) ::SetFocus(page);
ClickPage();
}

// JAWS can't read a page in IE before a click in it
void AgentWebView::ClickPage () {
if (clicked || !ready) return;
// In the margin, where there is nothing
const int x = 4, y = 4;
HWND page = FindPageWindow(webview);
POINT point = { x, y };
// Never click in another window
if (!page || !ClientToScreen(page, &point) || WindowFromPoint(point)!=page || GetForegroundWindow()!=(HWND)wxGetTopLevelParent(webview)->GetHandle()) return;
wxString blank;
if (!Execute(wxString::Format("ngpad.isBlank(%d, %d)", x, y), &blank) || blank!="true") return;
clicked = true;
wxUIActionSimulator bot;
bot.MouseMove(point.x, point.y);
bot.MouseClick();
}

AgentWebView::~AgentWebView () {
// Now rather than with its parent, as its events use this object
WebViewDialog::DestroyWebView(webview, edge);
}

wxWindow* AgentWebView::GetWindow () const {
return webview;
}

void AgentWebView::Run (const wxString& script) {
if (ready) Execute(script);
else queue.push_back(script);
}

bool AgentWebView::Execute (const wxString& script, wxString* result) {
if (edge) {
webview->RunScriptAsync(script);
return true;
}
// Errors would be shown in a message box
wxLogNull logNull;
if (webview->RunScript(script, result)) return true;
println("Agent page: error in {}", U(script.Left(100)));
return false;
}

void AgentWebView::OnMessage (const json& message) {
std::string command = message.value("command", "");
if (command=="ready") {
ready = true;
for (auto& script: queue) Execute(script);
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

void AgentWebView::SetShortcuts (const std::vector<wxAcceleratorEntry>& shortcuts0) {
shortcuts = shortcuts0;
// Keys pressed in Edge never reach wxWidgets: the page has to report them
if (!edge) return;
json list = json::array();
for (auto& s: shortcuts) list.push_back({ s.GetFlags(), ToPageKey(s.GetKeyCode()), s.GetCommand() });
Run("ngpad.setShortcuts(" + ToScript(list) + ");");
}

void AgentWebView::ShowEntry (const json& entry) {
Run("ngpad.add(" + ToScript(entry.value("kind", "")) + ", " + ToScript(ToHtml(entry, edge)) + ");");
}

void AgentWebView::ShowPartialAnswer (const std::string& text) {
Run("ngpad.update(" + ToScript(ToHtml({ {"kind", "answer"}, {"text", text} }, edge, false)) + ");");
}

void AgentWebView::ShowTranscript (const json& entries) {
json list = json::array();
for (auto& entry: entries) list.push_back(ToHtml(entry, edge));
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
if (!edge) {
FocusPage();
return;
}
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
