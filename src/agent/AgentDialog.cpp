#include "AgentDialog.hpp"
#include "AgentSession.hpp"
#include "AgentConversation.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include "../common/stringUtils.hpp"
#include "../common/SingleChoiceDialog.hpp"
#include <wx/filedlg.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/clipbrd.h>
#include <wx/image.h>
#include<algorithm>

// Minimum time between two updates of an answer being received, in milliseconds: a screen reader has to read the page again each time
#define PARTIAL_ANSWER_INTERVAL 1000

// Confirmation of a tool call. A long text to check (command, Lua script, list of replacements...) is shown in a read-only field
// which has the focus, so that it can be read first. For a command or a path, the value allowed by "for the session" or "always" can be edited.
static ToolConfirmation ShowConfirmDialog (wxWindow* parent, const wxString& title, ConfirmRequest& request) {
enum { ID_SESSION = wxID_HIGHEST + 1, ID_ALWAYS };
wxDialog dlg(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
auto sizer = new wxBoxSizer(wxVERTICAL);
wxString message = request.message;
bool canGrant = request.grant!=GrantKind::None;
if (request.grant==GrantKind::Tool) message += "\n" + U(format(GetTranslation("AgentGrantTool"), U(request.grantValue)));
auto label = new wxStaticText(&dlg, wxID_ANY, message);
label->Wrap(dlg.FromDIP(600));
sizer->Add(label, 0, wxALL | wxEXPAND, 5);
wxTextCtrl* details = nullptr, *grantText = nullptr;
if (!request.details.empty()) {
details = new wxTextCtrl(&dlg, wxID_ANY, request.details, wxDefaultPosition, dlg.FromDIP(wxSize(600, 250)), wxTE_MULTILINE | wxTE_READONLY | wxTE_RICH2 | wxHSCROLL | wxTE_DONTWRAP);
sizer->Add(details, 1, wxALL | wxEXPAND, 5);
}
if (canGrant && request.grant!=GrantKind::Tool) {
sizer->Add(new wxStaticText(&dlg, wxID_ANY, MSG(request.grant==GrantKind::Command? "AgentGrantCommand" : "AgentGrantPath")), 0, wxLEFT | wxRIGHT | wxTOP, 5);
grantText = new wxTextCtrl(&dlg, wxID_ANY, request.grantValue);
sizer->Add(grantText, 0, wxALL | wxEXPAND, 5);
}
auto buttons = new wxBoxSizer(wxHORIZONTAL);
std::vector<wxButton*> choices;
auto allow = new wxButton(&dlg, wxID_YES, MSG("AgentAllow"));
choices.push_back(allow);
if (canGrant) {
choices.push_back(new wxButton(&dlg, ID_SESSION, MSG("AgentAllowSession")));
choices.push_back(new wxButton(&dlg, ID_ALWAYS, MSG("AgentAllowAlways")));
}
auto deny = new wxButton(&dlg, wxID_NO, MSG("AgentDeny"));
choices.push_back(deny);
auto stop = new wxButton(&dlg, wxID_CANCEL, MSG("AgentStop"));
for (auto btn: choices) buttons->Add(btn, 0, wxALL, 5);
buttons->Add(stop, 0, wxALL, 5);
sizer->Add(buttons, 0, wxALIGN_RIGHT);
dlg.SetSizerAndFit(sizer);
auto defaultButton = request.denyByDefault? deny : allow;
defaultButton->SetDefault();
dlg.SetEscapeId(wxID_CANCEL);
for (auto btn: choices) btn->Bind(wxEVT_BUTTON, [&dlg, grantText](wxCommandEvent& e){
int id = e.GetId();
if ((id==ID_SESSION || id==ID_ALWAYS) && grantText && wxString(grantText->GetValue()).Trim(true).Trim(false).empty()) {
wxBell();
grantText->SetFocus();
return;
}
dlg.EndModal(id);
});
dlg.CentreOnParent();
if (details) details->SetFocus();
else defaultButton->SetFocus();
int result = dlg.ShowModal();
if (grantText) request.grantValue = grantText->GetValue();
switch(result){
case wxID_YES: return ToolConfirmation::Allow;
case ID_SESSION: return ToolConfirmation::AllowSession;
case ID_ALWAYS: return ToolConfirmation::AllowAlways;
case wxID_NO: return ToolConfirmation::Deny;
default: return ToolConfirmation::Stop;
}}

AgentDialog::AgentDialog (wxWindow* parent, const wxString& title, const AgentConfig& config, const wxString& root):
wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMINIMIZE_BOX | wxMAXIMIZE_BOX | wxDIALOG_NO_PARENT),
defaultTitle(title)
{
session = std::make_unique<AgentSession>(config, root);
session->SetConfirmCallback([this](ConfirmRequest& request){
// The dialog may be hidden while the agent is working
// The focus isn't moved, so that the reading position is found again after
ShowAgent(false);
return ShowConfirmDialog(this, U(session->GetConfig().name), request);
});

auto sizer = new wxBoxSizer(wxVERTICAL);
// The order of creation is the order of Tab: list, page, prompt, buttons
auto top = new wxBoxSizer(wxHORIZONTAL);
auto left = new wxBoxSizer(wxVERTICAL);
left->Add(new wxStaticText(this, wxID_ANY, MSG("AgentListLabel")), 0, wxLEFT | wxRIGHT | wxTOP, 5);
list = new AgentConversationList(this, this);
left->Add(list, 1, wxALL | wxEXPAND, 5);
top->Add(left, 0, wxEXPAND);
view = std::make_unique<AgentWebView>(this, this);
top->Add(view->GetWindow(), 1, wxEXPAND);
sizer->Add(top, 1, wxEXPAND);
sizer->Add(new wxStaticText(this, wxID_ANY, MSG("AgentPromptLabel")), 0, wxLEFT | wxRIGHT | wxTOP, 5);
prompt = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(-1, 90)), wxTE_MULTILINE | wxTE_RICH2);
sizer->Add(prompt, 0, wxALL | wxEXPAND, 5);
auto row = new wxBoxSizer(wxHORIZONTAL);
sendButton = new wxButton(this, IDM_AGENT_SEND, MSG("AgentSend"));
stopButton = new wxButton(this, IDM_AGENT_CANCEL, MSG("AgentStopButton"));
attachButton = new wxButton(this, IDM_AGENT_ATTACH, MSG("AgentAttachButton"));
// Their labels are completed by UpdateButtons
modelButton = new wxButton(this, IDM_AGENT_MODEL, MSG("AgentModelButton"));
effortButton = new wxButton(this, IDM_AGENT_EFFORT, MSG("AgentEffortButton"));
menuButton = new wxButton(this, IDM_AGENT_MENU, MSG("AgentMenu"));
for (auto btn: { sendButton, stopButton, attachButton, modelButton, effortButton, menuButton }) row->Add(btn, 0, wxALL, 5);
sizer->Add(row);
SetSizer(sizer);
SetSize(FromDIP(wxSize(1080, 600)));
CentreOnScreen();

InitShortcuts();
// Escape does nothing, to avoid closing the conversation by accident
SetEscapeId(wxID_NONE);

Bind(wxEVT_CHAR_HOOK, &AgentDialog::OnCharHook, this);
Bind(wxEVT_CLOSE_WINDOW, &AgentDialog::OnClose, this);
Bind(wxEVT_MENU, [this](wxCommandEvent& e){ DoAction(e.GetId()); });
Bind(wxEVT_BUTTON, [this](wxCommandEvent& e){ DoAction(e.GetId()); });
Bind(wxEVT_CHILD_FOCUS, [this](wxChildFocusEvent& e){
if (e.GetWindow() && e.GetWindow()!=this) lastFocus = e.GetWindow();
e.Skip();
});
partialTimer.SetOwner(this);
Bind(wxEVT_TIMER, [this](wxTimerEvent& e){ ShowPartialAnswer(); }, partialTimer.GetId());
Bind(wxEVT_IDLE, [this](wxIdleEvent& e){
UpdateButtons();
e.Skip();
});
// Other windows and programs also write conversations
Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& e){
if (e.GetActive()) CallAfter(&AgentDialog::UpdateList);
e.Skip();
});
ClearAgent();
UpdateButtons();
session->UpdateModels();
}

AgentDialog::~AgentDialog () {}

const wxString& AgentDialog::GetRoot () const {
return session->GetRoot();
}

// The only table of shortcuts of the window: used by wxWidgets when a native control has the focus, and by the page when it has it
void AgentDialog::InitShortcuts () {
std::vector<wxAcceleratorEntry> shortcuts = {
{ wxACCEL_NORMAL, WXK_F6, IDM_AGENT_NEXT_PANE },
{ wxACCEL_SHIFT, WXK_F6, IDM_AGENT_PREVIOUS_PANE },
{ wxACCEL_SHIFT, WXK_ESCAPE, IDM_AGENT_CANCEL },
{ wxACCEL_CTRL | wxACCEL_SHIFT, 'L', IDM_AGENT_CLEAR },
{ wxACCEL_CTRL, 'M', IDM_AGENT_MODEL },
{ wxACCEL_CTRL, 'S', IDM_AGENT_SAVE },
{ wxACCEL_CTRL | wxACCEL_SHIFT, 'S', IDM_AGENT_SAVE_AS },
{ wxACCEL_CTRL, 'O', IDM_AGENT_OPEN }
};
SetAcceleratorTable(wxAcceleratorTable(shortcuts.size(), &shortcuts[0]));
// Alt+letter already works between native controls
auto addMnemonic = [&](const wxString& label, int id){
wxString rest;
if (label.StartsWith("&", &rest) || !(rest = label.AfterFirst('&')).empty()) shortcuts.emplace_back(wxACCEL_ALT, wxToupper(rest[0]), id);
};
addMnemonic(MSG("AgentListLabel"), IDM_AGENT_FOCUS_LIST);
addMnemonic(MSG("AgentPromptLabel"), IDM_AGENT_FOCUS_PROMPT);
for (auto btn: { sendButton, stopButton, attachButton, modelButton, effortButton, menuButton }) addMnemonic(btn->GetLabel(), btn->GetId());
view->SetShortcuts(shortcuts);
}

void AgentDialog::ShowAgent (bool focusPrompt) {
if (IsIconized()) Iconize(false);
Show();
Raise();
if (focusPrompt) prompt->SetFocus();
}

// Name of a level to show to the user
static std::string GetEffortName (const std::string& effort) {
return effort.empty()? GetTranslation("AgentEffortDefault") : effort;
}

void AgentDialog::UpdateButtons () {
bool busy = IsBusy();
auto update = [this](wxButton* btn, bool enable){
if (btn->IsEnabled()==enable) return;
if (!enable && lastFocus==btn) {
// A disabled button would keep the focus and make the keyboard unusable. In background, wait until the window is active again.
if (!IsActive()) return;
prompt->SetFocus();
}
btn->Enable(enable);
};
update(sendButton, !busy);
update(stopButton, busy);
// The list of models can arrive at any time, even asked by another window
auto levels = session->GetEffortLevels();
update(effortButton, !levels.empty());
auto setLabel = [this](wxButton* btn, const char* key, const std::string& value){
wxString text = U(value);
text.Replace("&", "&&");
wxString label = value.empty()? MSG(key) : wxString(U(format(GetTranslation(key), U(text))));
if (btn->GetLabel()==label) return;
btn->SetLabel(label);
btn->InvalidateBestSize();
Layout();
};
setLabel(modelButton, "AgentModelButton", session->GetModel().empty()? GetTranslation("AgentEffortDefault") : session->GetModel());
setLabel(effortButton, "AgentEffortButton", GetEffortName(session->GetActiveEffort()));
if (attachments.empty()) setLabel(attachButton, "AgentAttachButton", "");
else setLabel(attachButton, "AgentAttachButtonCount", std::to_string(attachments.size()));
}

void AgentDialog::SendInput () {
if (IsBusy()) {
wxBell();
wxGetApp().SayText(MSG("AgentBusy"));
return;
}
wxString text = prompt->GetValue();
prompt->SetFocus();
if (wxString(text).Trim().empty()) {
wxBell();
return;
}
prompt->Clear();
// Commands don't use the attachments, which stay for the next message
AgentAttachments sent;
if (!wxString(text).Trim(false).StartsWith("/")) sent.swap(attachments);
Send(text, sent);
}

void AgentDialog::RestorePrompt (const wxString& text, const AgentAttachments& sent) {
// Another one may have been started in the meantime
if (!prompt->IsEmpty()) return;
prompt->SetValue(text);
prompt->SetInsertionPointEnd();
if (attachments.empty()) attachments = sent;
}

void AgentDialog::SayAttachments () {
wxString line = AgentTranscript::GetAttachmentLine({ {"attachments", GetAttachmentNames(attachments)} });
wxGetApp().SayText(line.empty()? MSG("AgentNoAttachment") : line);
}

void AgentDialog::AttachFiles (const wxArrayString& paths) {
wxString errors;
size_t before = attachments.size();
{
wxBusyCursor wait;
for (auto& path: paths) {
AgentAttachment attachment;
wxString error;
if (AgentAttachment::FromFile(path, session->GetConfig().limits.attachmentMaxBytes, attachment, error)) attachments.push_back(attachment);
else errors << (errors.empty()? "" : "\n") << error;
}}
UpdateButtons();
if (!errors.empty()) wxMessageBox(errors, MSG("Error"), wxICON_ERROR | wxOK, this);
prompt->SetFocus();
if (attachments.size()>before) SayAttachments();
}

void AgentDialog::ChooseAttachments () {
// An empty directory is the last one used by the system
wxFileDialog fd(this, MSG("AgentAttachFiles"), attachments.empty()? GetRoot() : wxString(), wxEmptyString, wxFileSelectorDefaultWildcardStr, wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
if (wxID_OK!=fd.ShowModal()) return;
wxArrayString paths;
fd.GetPaths(paths);
AttachFiles(paths);
}

void AgentDialog::ShowAttachMenu () {
if (attachments.empty()) {
ChooseAttachments();
return;
}
enum { ID_REMOVE_ALL = 1, ID_REMOVE };
wxMenu menu;
menu.Append(IDM_AGENT_ATTACH_FILES, MSG("AgentAttachFiles") + "...");
menu.AppendSeparator();
for (size_t i=0; i<attachments.size(); i++) {
wxString name = U(attachments[i].name);
name.Replace("&", "&&");
menu.Append(ID_REMOVE + i, U(format(GetTranslation("AgentAttachRemove"), U(name))));
}
if (attachments.size()>1) menu.Append(ID_REMOVE_ALL, MSG("AgentAttachRemoveAll"));
attachButton->SetFocus();
int id = attachButton->GetPopupMenuSelectionFromUser(menu, wxPoint(0, attachButton->GetClientSize().y));
if (id==wxID_NONE) return;
if (id==IDM_AGENT_ATTACH_FILES) {
ChooseAttachments();
return;
}
if (id==ID_REMOVE_ALL) attachments.clear();
else attachments.erase(attachments.begin() + (id - ID_REMOVE));
UpdateButtons();
SayAttachments();
}

bool AgentDialog::PasteAttachments () {
auto& cb = *wxClipboard::Get();
wxArrayString paths;
wxImage image;
{
if (!cb.Open()) return false;
finally __f([&](){ cb.Close(); });
// Many programs give an image of the text in addition to the text itself
if (cb.IsSupported(wxDF_UNICODETEXT) || cb.IsSupported(wxDF_TEXT)) return false;
if (cb.IsSupported(wxDF_FILENAME)) {
wxFileDataObject files;
if (cb.GetData(files)) paths = files.GetFilenames();
}
else if (cb.IsSupported(wxDF_BITMAP)) {
wxBitmapDataObject bitmap;
if (cb.GetData(bitmap) && bitmap.GetBitmap().IsOk()) image = bitmap.GetBitmap().ConvertToImage();
}}
if (!paths.empty()) {
AttachFiles(paths);
return true;
}
if (!image.IsOk()) return false;
AgentAttachment attachment;
wxString error;
if (AgentAttachment::FromImage(image, format("image-{}.png", pastedImages +1), session->GetConfig().limits.attachmentMaxBytes, attachment, error)) {
pastedImages++;
attachments.push_back(attachment);
UpdateButtons();
SayAttachments();
}
else wxMessageBox(error, MSG("Error"), wxICON_ERROR | wxOK, this);
return true;
}

void AgentDialog::SwitchPane (bool forward) {
// Buttons come after the prompt
wxWindow* panes[] = { list, view->GetWindow(), prompt };
int count = WXSIZEOF(panes), current = count;
for (int i=0; i<count; i++) if (lastFocus==panes[i]) current = i;
int next = forward? (current>=count? 0 : (current +1) %count) : (current +count -1) %count;
if (current>=count && !forward) next = count -1;
if (panes[next]==view->GetWindow()) view->Focus();
else panes[next]->SetFocus();
}

static wxString FormatToolCall (const std::string& name, const nlohmann::json& args, const ToolResult& result) {
wxString argText;
// For tools modifying files, other arguments can be the whole content of a file: only the paths are shown
auto tool = AgentTools::Find(name);
bool pathOnly = tool && tool->modifiesFiles;
if (args.is_object()) for (auto& [key, value]: args.items()) {
if (pathOnly && key!="path" && key!="new_path") continue;
if (!argText.empty()) argText << ", ";
argText << U(key) << ": " << U(value.is_string()? value.get<std::string>() : value.dump());
}
else if (args.is_string()) argText = U(args.get<std::string>());
wxString summary = U(result.text.substr(0, result.text.find('\n')));
if (summary.size()>150) summary = summary.Left(150) + wxString::FromUTF8("…");
return U(format(GetTranslation("AgentToolCall"), name, U(argText), U(summary)));
}

static std::string FormatTokenCounts (const TokenUsage& usage) {
std::string text = format(GetTranslation("AgentTokensInput"), usage.input);
if (usage.hasCached) text += " " + format(GetTranslation("AgentTokensCached"), usage.cached);
text += ", " + format(GetTranslation("AgentTokensOutput"), usage.output);
if (usage.requests>1) text += ", " + format(GetTranslation("AgentTokensRequests"), usage.requests);
return text;
}

static wxString FormatTokenUsage (const TokenUsage& usage) {
if (!usage.hasUsage) return wxEmptyString;
return U(format(GetTranslation("AgentTokens"), FormatTokenCounts(usage)));
}

static wxString FormatTotalTokenUsage (const TokenUsage& usage) {
if (usage.requests==0) return MSG("AgentTokensNoRequest");
if (!usage.hasUsage) return MSG("AgentTokensUnavailable");
return U(format(GetTranslation("AgentTokensTotal"), FormatTokenCounts(usage)) + "\n" + format(GetTranslation("AgentTokensContext"), usage.lastInput));
}

bool AgentDialog::IsBusy () {
return session && session->IsBusy();
}

static wxString FormatModelList (const std::vector<std::string>& models, const std::string& current) {
if (models.empty()) return MSG("AgentNoModel");
wxString text = MSG("AgentModelList");
for (auto& m: models) {
text << "\n" << U(m);
if (m==current) text << " " << MSG("AgentCurrentModel");
}
return text;
}

void AgentDialog::AddEntry (const std::string& kind, const wxString& text, const wxString& stats, const std::string& reasoning, const nlohmann::json& attachments) {
view->ShowEntry(transcript.Add(kind, text, stats, reasoning, attachments));
}

void AgentDialog::Send (const wxString& prompt, const AgentAttachments& attachments) {
if (!session) return;
AddEntry("prompt", prompt, wxEmptyString, "", GetAttachmentNames(attachments));
wxString text = prompt;
text.Trim(true).Trim(false);
if (text.StartsWith("/")) {
wxString name = text.Mid(1).BeforeFirst(' '), arg = text.Mid(1).AfterFirst(' ');
arg.Trim(false);
ExecuteCommand(name.Lower(), arg);
}
else SendPrompt(prompt, attachments);
UpdateButtons();
}

void AgentDialog::ShowPartialAnswer () {
if (IsBusy()) view->ShowPartialAnswer(session->GetPartialText());
}

void AgentDialog::OnText (const std::string& text, bool complete) {
if (complete) {
partialTimer.Stop();
AddEntry("step", U(text));
return;
}
if (partialTimer.IsRunning() || trim_copy(text).empty()) return;
view->ShowPartialAnswer(text);
partialTimer.StartOnce(PARTIAL_ANSWER_INTERVAL);
if (answerStarted) return;
answerStarted = true;
wxGetApp().SayText(U(format(GetTranslation("AgentAnswerStarted"), session->GetConfig().name)));
}

void AgentDialog::SendPrompt (const wxString& prompt, const AgentAttachments& attachments) {
auto& app = wxGetApp();
wxString name = U(session->GetConfig().name);
transcript.BeginExchange();
answerStarted = false;
auto onToolCall = [this](const std::string& toolName, const nlohmann::json& args, const ToolResult& result){
AddEntry("tool", FormatToolCall(toolName, args, result));
wxGetApp().SayText(U(format(GetTranslation("AgentToolCallSay"), toolName)));
};
bool sent = session->Send(prompt, attachments, [this, name, prompt, attachments](bool success, const wxString& text){
auto& app = wxGetApp();
partialTimer.Stop();
transcript.EndExchange(success);
if (success) {
AddEntry("answer", text, FormatTokenUsage(session->GetLastUsage()), session->GetLastReasoning());
app.SayText(U(format(GetTranslation("AgentAnswerReceived"), U(name))));
}
else {
// What was received stays readable, but the model won't know it
std::string partial = session->GetPartialText();
if (!trim_copy(partial).empty()) AddEntry("partial", U(partial));
AddEntry("error", text);
RestorePrompt(prompt, attachments);
app.SayText(name + ": " + text);
}
AutoSave();
}, onToolCall, [this](const std::string& text, bool complete){ OnText(text, complete); });
if (sent) app.SayText(MSG("AgentThinking"));
else {
transcript.EndExchange(false);
AddEntry("error", MSG("AgentSendFailed"));
RestorePrompt(prompt, attachments);
}}

void AgentDialog::ExecuteCommand (const wxString& name, const wxString& arg) {
auto& app = wxGetApp();
if (name=="clear") {
ClearAgent();
app.SayText(MSG("AgentCleared"));
}
else if (name=="model") {
if (arg.empty()) ShowModelList();
else ChangeModel(arg);
}
else if (name=="refresh") RefreshModels();
else if (name=="effort") ChangeEffort(arg);
else if (name=="undo") UndoLastExchange(false);
else if (name=="retry") UndoLastExchange(true);
else if (name=="save") SaveConversation();
else if (name=="title") {
SetCustomTitle(arg);
wxString msg = U(format(GetTranslation("AgentTitleChanged"), U(GetTitle())));
AddEntry("info", msg);
app.SayText(msg);
}
else if (name=="tokens") {
wxString text = FormatTotalTokenUsage(session->GetTotalUsage());
AddEntry("info", text);
app.SayText(text.BeforeFirst('\n'));
}
else if (name=="help") AddEntry("info", MSG("AgentHelp"));
else {
wxString msg = U(format(GetTranslation("AgentUnknownCommand"), U(name)));
AddEntry("info", msg);
app.SayText(msg);
}
// The output of the command is part of the conversation; after /clear, nothing is saved until the next successful exchange
AutoSave();
}

// Without argument: current level and list of levels; "default": nothing is sent, the server chooses
void AgentDialog::ChangeEffort (const wxString& arg) {
auto change = [this, arg](){
std::string wanted = U(wxString(arg).Lower());
auto levels = session->GetEffortLevels();
bool reset = wanted=="default", valid = reset || std::find(levels.begin(), levels.end(), wanted)!=levels.end();
wxString msg;
if (valid) session->SetEffort(reset? "" : wanted);
else if (!wanted.empty() && !levels.empty()) msg = U(format(GetTranslation("AgentEffortUnknown"), U(arg))) + "\n";
if (levels.empty()) msg += MSG("AgentEffortUnavailable");
else msg += U(format(GetTranslation("AgentEffortCurrent"), GetEffortName(session->GetActiveEffort())));
if (!valid && !levels.empty()) {
std::string list;
for (auto& l: levels) list += (list.empty()? "" : ", ") + l;
msg += "\n" + U(format(GetTranslation("AgentEffortLevels"), list));
}
AddEntry("info", msg);
wxGetApp().SayText(msg.BeforeFirst('\n'));
AutoSave();
};
// Even an old list tells what the model can do. Without any, ask for it; if it fails, only the configuration can tell.
if (AgentModels::GetKnown(session->GetConfig().url)) change();
else session->ListModels([change](const AgentModelListPtr&, const wxString&){ change(); });
}

void AgentDialog::ShowEffortDialog () {
if (IsBusy()) {
wxBell();
wxGetApp().SayText(MSG("AgentBusy"));
return;
}
auto levels = session->GetEffortLevels();
if (levels.empty()) {
wxBell();
wxGetApp().SayText(MSG("AgentEffortUnavailable"));
return;
}
levels.insert(levels.begin(), "");
wxArrayString names;
int selection = 0;
for (size_t i=0; i<levels.size(); i++) {
names.push_back(U(GetEffortName(levels[i])));
if (levels[i]==session->GetActiveEffort()) selection = i;
}
SingleChoiceDialog dlg(this, MSG("AgentChooseEffort"), MSG("AgentChooseEffortMsg"), names, selection);
if (wxID_OK!=dlg.ShowModal()) return;
int i = dlg.GetSelection();
if (i<0) return;
session->SetEffort(levels[i]);
wxGetApp().SayText(U(format(GetTranslation("AgentEffortCurrent"), GetEffortName(levels[i]))));
UpdateButtons();
AutoSave();
}

void AgentDialog::SetCustomTitle (const wxString& title) {
customTitle = title;
customTitle.Trim(true).Trim(false);
SetTitle(customTitle.empty()? defaultTitle : customTitle);
}

static wxString GetListError (const wxString& error) {
return MSG("AIError") + " " + error;
}

void AgentDialog::ShowModelList () {
session->ListModels([this](const AgentModelListPtr& list, const wxString& error){
auto models = list? list->GetNames(session->GetModel()) : std::vector<std::string>();
AddEntry("info", list? FormatModelList(models, session->GetModel()) : GetListError(error));
wxGetApp().SayText(list? U(format(GetTranslation("AgentModelCount"), models.size())) : error);
});
}

void AgentDialog::RefreshModels () {
session->ListModels([this](const AgentModelListPtr& list, const wxString& error){
wxString text = list? U(format(GetTranslation("AgentModelCount"), list->GetNames(session->GetModel()).size())) : GetListError(error);
AddEntry("info", text);
wxGetApp().SayText(text);
AutoSave();
}, true);
}

wxString AgentDialog::SetModel (const std::string& model) {
bool hadEffort = !session->GetActiveEffort().empty();
session->SetModel(model);
UpdateButtons();
if (!hadEffort || !session->GetActiveEffort().empty()) return wxEmptyString;
session->SetEffort("");
return U(format(GetTranslation("AgentEffortReset"), GetEffortName("")));
}

void AgentDialog::ChangeModel (const wxString& name) {
std::string wanted = U(name);
session->ListModels([this, wanted](const AgentModelListPtr& list, const wxString& error){
wxString text;
const AgentModel* model = list? list->Find(wanted) : nullptr;
if (!list) text = GetListError(error);
else if (model) {
text = MSG("AgentModelOK");
wxString effort = SetModel(model->id);
if (!effort.empty()) text << ". " << effort;
}
else text = MSG("AgentModelNotFound") + "\n" + FormatModelList(list->GetNames(session->GetModel()), session->GetModel());
AddEntry("info", text);
wxGetApp().SayText(text.BeforeFirst('\n'));
AutoSave();
});
}

void AgentDialog::ShowModelDialog () {
if (!session || IsBusy()) {
wxBell();
return;
}
session->ListModels([this](const AgentModelListPtr& list, const wxString& error){
auto models = list? list->GetNames(session->GetModel()) : std::vector<std::string>();
if (models.empty()) {
wxMessageBox(list? MSG("AgentNoModel") : error, MSG("Error"), wxICON_ERROR | wxOK, this);
return;
}
wxArrayString names;
int selection = 0;
auto current = list->Find(session->GetModel());
for (size_t i=0; i<models.size(); i++) {
names.push_back(U(models[i]));
if (models[i]==(current? current->id : session->GetModel())) selection = i;
}
SingleChoiceDialog dlg(this, MSG("AgentChooseModel"), MSG("AgentChooseModelMsg"), names, selection);
if (wxID_OK!=dlg.ShowModal()) return;
int i = dlg.GetSelection();
if (i<0) return;
wxString effort = SetModel(models[i]);
wxGetApp().SayText(U(format(GetTranslation("AgentModelChanged"), models[i])) + (effort.empty()? wxString() : ". " + effort));
AutoSave();
});
}

void AgentDialog::UndoLastExchange (bool retry) {
wxString prompt;
AgentAttachments sent;
if (!transcript.HasExchange() || !session->UndoLastExchange(&prompt, &sent)) {
AddEntry("info", MSG("AgentNothingToUndo"));
wxGetApp().SayText(MSG("AgentNothingToUndo"));
return;
}
// Removes the last exchange and everything written after it, including this command
view->TruncateFrom(transcript.RemoveLastExchange());
if (retry) Send(prompt, sent);
else wxGetApp().SayText(MSG("AgentUndone"));
}

nlohmann::ordered_json AgentDialog::BuildConversationData (const wxString& path) {
using ordered_json = nlohmann::ordered_json;
auto& config = session->GetConfig();
// While an exchange is in progress, only the completed exchanges are saved
auto messages = session->GetMessages(true);
ordered_json data = ordered_json::object();
// Metadata: simple values only, all before systemPrompt, because ReadConversationInfo stops there
data["format"] = AGENT_CONVERSATION_FORMAT;
data["version"] = AGENT_CONVERSATION_VERSION;
data["title"] = U(customTitle);
data["preview"] = MakeConversationPreview(messages);
data["agent"] = config.name;
data["api"] = config.api;
data["root"] = U(GetRoot());
wxString rootRelative = GetRootRelative(path, GetRoot());
if (!rootRelative.empty()) data["rootRelative"] = U(rootRelative);
data["model"] = session->GetModel();
data["effort"] = session->GetEffort();
auto entries = transcript.GetCompletedEntries();
// Order of the list of conversations: opening or renaming a conversation doesn't change it
wxDateTime lastMessage = AgentTranscript::GetLastMessageTime(entries);
if (!lastMessage.IsValid()) lastMessage = openedDate.IsValid()? openedDate : wxDateTime::Now();
data["lastMessage"] = AgentTranscript::TimeToString(lastMessage);
data["autoSaved"] = autoFile;
// Computed at the first request of the conversation, and reused as is when the conversation is opened again
data["systemPrompt"] = session->GetSystemPrompt();
data["usage"] = ordered_json(session->GetTotalUsage().ToJson());
data["messages"] = ordered_json(messages);
data["transcript"] = ordered_json(entries);
return data;
}

bool AgentDialog::WriteConversation (const wxString& path, bool automatic, wxString& error) {
bool previous = autoFile;
autoFile = automatic;
auto data = BuildConversationData(path);
autoFile = previous;
return WriteConversationFile(path, data, error);
}

bool AgentDialog::ExportText (const wxString& path) {
wxString ext = wxFileName(path).GetExt().Lower();
std::string text = U(transcript.ToText(ext=="md" || ext=="markdown"));
wxFile file(path, wxFile::write);
return file.IsOpened() && file.Write(text.data(), text.size());
}

void AgentDialog::AutoSave () {
if (!session) return;
if (filePath.empty()) {
// Nothing is saved before the first successful exchange
if (session->GetMessages(true).empty()) return;
filePath = MakeAutoConversationPath(GetConversationsDir(session->GetConfig(), GetRoot()), GetRoot());
autoFile = true;
}
wxString error;
if (WriteConversation(filePath, autoFile, error)) {
UpdateList();
return;
}
// Shown only once, so that a directory which can't be written doesn't make the agent unusable
println("Automatic save failed: {}", U(error));
if (autoSaveErrorShown) return;
autoSaveErrorShown = true;
wxMessageBox(error, MSG("Error"), wxICON_ERROR | wxOK, this);
}

void AgentDialog::SaveConversation () {
if (filePath.empty() || autoFile) {
SaveConversationAs();
return;
}
wxString error;
if (!WriteConversation(filePath, false, error)) {
wxMessageBox(error, MSG("Error"), wxICON_ERROR | wxOK, this);
return;
}
wxGetApp().SayText(MSG("AgentSaved"));
}

void AgentDialog::SaveConversationAs () {
wxString dir = !filePath.empty() && !autoFile? wxFileName(filePath).GetPath() : GetConversationsDir(session->GetConfig(), GetRoot());
wxString name = customTitle.empty()? wxString(U(session->GetConfig().name)) : customTitle;
for (auto c: wxString("\\/:*?\"<>|")) name.Replace(wxString(c), "_");
wxFileDialog fd(this, MSG("AgentSave"), dir, name + AGENT_CONVERSATION_EXT, GetConversationFileFilter() + "|" + MSG("AgentSaveFilter"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
if (wxID_OK!=fd.ShowModal()) return;
wxString path = fd.GetPath();
// Markdown or text: only an export of the journal, which can't be opened again
if (fd.GetFilterIndex()!=0 && !HasConversationExtension(path)) {
if (!ExportText(path)) wxMessageBox(MSG("AgentSaveError"), MSG("Error"), wxICON_ERROR | wxOK, this);
else wxGetApp().SayText(MSG("AgentSaved"));
return;
}
wxString fullPath = AddConversationExtension(path);
if (fullPath!=path && wxFileExists(fullPath) && wxYES!=wxMessageBox(U(format(GetTranslation("AgentFileExists"), U(fullPath))), MSG("AgentSave"), wxYES_NO | wxICON_QUESTION, this)) return;
wxString error;
if (!WriteConversation(fullPath, false, error)) {
wxMessageBox(error, MSG("Error"), wxICON_ERROR | wxOK, this);
return;
}
// The automatic file is useless once the conversation is saved elsewhere
if (autoFile && !filePath.empty() && !wxFileName(filePath).SameAs(wxFileName(fullPath))) wxRemoveFile(filePath);
filePath = fullPath;
autoFile = false;
UpdateList();
wxGetApp().SayText(MSG("AgentSaved"));
}

void AgentDialog::OpenConversation () {
wxString dir = !filePath.empty() && !autoFile? wxFileName(filePath).GetPath() : GetConversationsDir(session->GetConfig(), GetRoot());
if (!wxDirExists(dir)) dir = wxEmptyString;
wxFileDialog fd(this, MSG("AgentOpenConversation"), dir, wxEmptyString, GetConversationFileFilter(), wxFD_OPEN | wxFD_FILE_MUST_EXIST);
if (wxID_OK!=fd.ShowModal()) return;
wxGetApp().OpenAgentConversation(fd.GetPath(), this);
}

static nlohmann::json BuildTranscriptFromMessages (const nlohmann::json& messages) {
// For a file without journal, for example written by hand: only messages and texts of the model
nlohmann::json t = nlohmann::json::array();
for (auto& m: messages) {
std::string role = m.value("role", "");
std::string content = m.contains("content")? GetContentText(m["content"]) : "";
bool hasToolCalls = m.contains("tool_calls") && m["tool_calls"].is_array() && !m["tool_calls"].empty();
if (role=="user") t.push_back({ {"kind", "prompt"}, {"text", content}, {"attachments", GetAttachmentNames(GetContentAttachments(m.value("content", nlohmann::json())))} });
else if (role=="assistant" && !content.empty()) t.push_back({ {"kind", hasToolCalls? "step" : "answer"}, {"text", content} });
}
return t;
}

bool AgentDialog::LoadConversation (const nlohmann::json& data, const wxString& path) {
if (!session || IsBusy()) return false;
// The current conversation stays in its file
AutoSave();
ConversationInfo info;
openedDate = ReadConversationInfo(path, info)? info.date : wxDateTime();
if (!session->Restore(data["messages"], TokenUsage::FromJson(data.value("usage", nlohmann::json::object())), data.contains("systemPrompt")? data["systemPrompt"] : nlohmann::json())) return false;
std::string model = data.contains("model") && data["model"].is_string()? data["model"].get<std::string>() : "";
// Never those of the previous conversation
session->SetModel(model.empty()? session->GetConfig().model : model);
session->SetEffort(data.contains("effort") && data["effort"].is_string()? data["effort"].get<std::string>() : session->GetConfig().effort);
transcript.Restore(data.contains("transcript") && data["transcript"].is_array()? data["transcript"] : BuildTranscriptFromMessages(data["messages"]));
view->ShowTranscript(transcript.GetEntries());
SetCustomTitle(U(data.contains("title") && data["title"].is_string()? data["title"].get<std::string>() : ""));
filePath = path;
autoFile = data.value("autoSaved", false);
autoSaveErrorShown = false;
UpdateList();
wxGetApp().SayText(MSG("AgentConversationOpened"));
return true;
}

void AgentDialog::CancelRequest () {
if (!session || !session->Cancel()) wxBell();
}

void AgentDialog::CloseAgent () {
Close();
}

void AgentDialog::ClearAgent (bool save) {
// A new conversation, saved in a new file; the previous one stays in its file
if (session && save) AutoSave();
if (session) session->Clear();
partialTimer.Stop();
transcript.Clear();
filePath.clear();
autoFile = false;
autoSaveErrorShown = false;
openedDate = wxDateTime();
view->Reset();
UpdateList();
}

void AgentDialog::UpdateList () {
if (session && !IsBeingDeleted()) list->Update(session->GetConfig(), GetRoot(), filePath);
}

void AgentDialog::OnListOpen (const wxString& path, bool newWindow) {
// A conversation already open is shown in its window, even if this one is working
if (!newWindow && IsBusy() && !wxGetApp().FindAgentByFile(path)) {
wxBell();
wxGetApp().SayText(MSG("AgentBusy"));
return;
}
wxGetApp().OpenAgentConversation(path, this, wxEmptyString, newWindow);
}

void AgentDialog::OnListRename (const wxString& path, const wxString& title) {
// An open conversation is renamed by its window, which would otherwise write the old title again
if (auto dlg = wxGetApp().FindAgentByFile(path)) {
dlg->SetCustomTitle(title);
dlg->AutoSave();
}
else {
wxString error;
if (!RenameConversationFile(path, title, error)) wxMessageBox(error, MSG("Error"), wxICON_ERROR | wxOK, this);
}
UpdateList();
}

void AgentDialog::OnListDelete (const wxString& path) {
auto canDelete = [&](){
auto dlg = wxGetApp().FindAgentByFile(path);
if (!dlg || (dlg==this && !IsBusy())) return true;
wxMessageBox(MSG(dlg==this? "AgentBusy" : "AgentDeleteOpen"), MSG("AgentDeleteTitle"), wxICON_INFORMATION | wxOK, this);
return false;
};
if (!canDelete()) return;
if (wxYES!=wxMessageBox(U(format(GetTranslation("AgentDeleteConfirm"), U(list->GetName(path)))), MSG("AgentDeleteTitle"), wxYES_NO | wxICON_QUESTION, this)) return;
// It may have been opened or used in the meantime
if (!canDelete()) return;
if (!wxMoveToTrash(path)) {
wxMessageBox(MSG("AgentDeleteError"), MSG("Error"), wxICON_ERROR | wxOK, this);
return;
}
if (wxGetApp().FindAgentByFile(path)==this) {
SetCustomTitle(wxEmptyString);
ClearAgent(false);
}
else UpdateList();
wxGetApp().SayText(MSG("AgentDeleted"));
}

void AgentDialog::OnCharHook (wxKeyEvent& e) {
int key = e.GetKeyCode(), mod = e.GetModifiers();
if (list->HandleKey(key, mod)) return;
if (list->IsEditing()) e.Skip();
else if (prompt->HasFocus() && (key==WXK_RETURN || key==WXK_NUMPAD_ENTER) && mod==wxMOD_CONTROL) SendInput();
else if (prompt->HasFocus() && ((key=='V' && mod==wxMOD_CONTROL) || (key==WXK_INSERT && mod==wxMOD_SHIFT)) && PasteAttachments()) return;
// Escape alone does nothing, to avoid closing the conversation by accident
else if (key!=WXK_ESCAPE || mod!=wxMOD_NONE) e.Skip();
}

void AgentDialog::OnClose (wxCloseEvent& e) {
// The conversation is already saved after each exchange; a pending request is abandoned by the session destructor
if (e.CanVeto() && IsBusy() && wxYES!=wxMessageBox(MSG("AgentCloseBusy"), GetTitle(), wxYES_NO | wxICON_QUESTION, this)) {
e.Veto();
return;
}
AutoSave();
Destroy();
}

void AgentDialog::OnPageShortcut (int id) { DoAction(id, true); }
void AgentDialog::OnPageFocus () { lastFocus = view->GetWindow(); }
void AgentDialog::OnPageCopy (size_t entry) { CopyMessage(entry); }

void AgentDialog::OnPageLeave (bool forward) {
if (forward) prompt->SetFocus();
else list->SetFocus();
}

void AgentDialog::OnPageMenu (size_t entry, const wxString& selection, const wxPoint& pos) {
ShowMenu(view->GetWindow(), pos, true, entry, selection);
}

void AgentDialog::CopyMessage (size_t entry) {
auto& entries = transcript.GetEntries();
if (entry>=entries.size()) {
// Unknown: the last answer
for (entry=entries.size(); entry>0 && entries[entry -1]["kind"]!="answer"; ) entry--;
if (entry--==0) {
wxBell();
return;
}}
wxString text = U(entries[entry].value("text", ""));
SetClipboardText(text);
wxString start = wxString(text).Trim(false).BeforeFirst('\n').Trim();
if (start.size()>60) start = start.Left(60) + wxString::FromUTF8("…");
wxGetApp().SayText(U(format(GetTranslation("AgentMessageCopied"), U(start))));
}

void AgentDialog::ShowMenu (wxWindow* win, const wxPoint& pos, bool page, size_t entry, const wxString& selection) {
wxMenu menu;
if (page) {
menu.Append(wxID_COPY);
menu.Append(wxID_SELECTALL);
menu.Enable(wxID_COPY, !selection.empty());
}
bool known = entry<transcript.GetEntries().size();
menu.Append(IDM_AGENT_COPY_MESSAGE, MSG(known? "AgentCopyMessage" : "AgentCopyLastAnswer"));
menu.AppendSeparator();
menu.Append(IDM_AGENT_ATTACH_FILES, MSG("AgentAttachFiles") + "...");
menu.Append(IDM_AGENT_SAVE, MSG("AgentSave") + "\tCtrl+S");
menu.Append(IDM_AGENT_SAVE_AS, MSG("AgentSaveAs") + "...\tCtrl+Shift+S");
menu.Append(IDM_AGENT_OPEN, MSG("AgentOpenConversation") + "...\tCtrl+O");
menu.Append(IDM_AGENT_CLEAR, MSG("AgentClear") + "\tCtrl+Shift+L");
menu.Append(IDM_AGENT_MODEL, MSG("AgentChooseModel") + "...\tCtrl+M");
menu.Append(IDM_AGENT_EFFORT, MSG("AgentChooseEffort") + "...");
menu.Enable(IDM_AGENT_EFFORT, effortButton->IsEnabled());
menu.Append(IDM_AGENT_CANCEL, MSG("AgentCancel") + "\tShift+Esc");
menu.AppendSeparator();
menu.Append(IDM_AGENT_CLOSE, MSG("AgentClose"));
menu.Enable(IDM_AGENT_CANCEL, IsBusy());
int id = win->GetPopupMenuSelectionFromUser(menu, pos);
switch(id){
case wxID_NONE: break;
case wxID_COPY: SetClipboardText(selection); break;
case wxID_SELECTALL: view->SelectAll(); break;
case IDM_AGENT_COPY_MESSAGE: CopyMessage(entry); break;
default: DoAction(id, page); break;
}}

void AgentDialog::DoAction (int id, bool fromPage) {
switch(id){
case IDM_AGENT_SEND: SendInput(); break;
case IDM_AGENT_ATTACH: ShowAttachMenu(); break;
case IDM_AGENT_ATTACH_FILES: ChooseAttachments(); break;
case IDM_AGENT_MENU:
menuButton->SetFocus();
ShowMenu(menuButton, wxPoint(0, menuButton->GetClientSize().y), false);
break;
case IDM_AGENT_FOCUS_LIST: list->SetFocus(); break;
case IDM_AGENT_FOCUS_PROMPT: prompt->SetFocus(); break;
case IDM_AGENT_NEXT_PANE: SwitchPane(true); break;
case IDM_AGENT_PREVIOUS_PANE: SwitchPane(false); break;
case IDM_AGENT_CLEAR:
ClearAgent();
wxGetApp().SayText(MSG("AgentCleared"));
break;
case IDM_AGENT_MODEL: ShowModelDialog(); break;
case IDM_AGENT_EFFORT: ShowEffortDialog(); break;
case IDM_AGENT_CANCEL: CancelRequest(); break;
case IDM_AGENT_SAVE: SaveConversation(); break;
case IDM_AGENT_SAVE_AS: SaveConversationAs(); break;
case IDM_AGENT_OPEN:
if (IsBusy()) wxBell();
else OpenConversation();
break;
case IDM_AGENT_CLOSE: CloseAgent(); break;
}}
