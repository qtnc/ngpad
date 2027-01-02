#include "ConsoleView.hpp"
#include "ConsoleDocument.hpp"
#include "ConsoleEditor.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include<atomic>
#include<thread>

wxIMPLEMENT_DYNAMIC_CLASS(ConsoleView, wxView);


wxString LuaGetBanner ();

void ConsoleView::AddToHistory (const wxString& s) {
auto it = std::find(history.begin(), history.end(), s);
if (it!=history.end()) history.erase(it);
if (history.size()>=100) history.erase(history.begin());
history.push_back(s);
}

bool ConsoleView::OnCreate (wxDocument* wxdoc, long flags) {
if (!AbstractView::OnCreate(wxdoc, flags)) return false;
auto doc = static_cast<ConsoleDocument*>(wxdoc);
auto& app = wxGetApp();
auto childWindow = GetFrame();
auto sizer = new wxBoxSizer(wxVERTICAL);

editor = new ConsoleEditor(this, childWindow, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_DONTWRAP | wxHSCROLL | wxVSCROLL | wxTE_RICH2 | wxTE_MULTILINE);
sizer->Add(editor, 1, wxEXPAND);
childWindow->SetSizerAndFit(sizer);
editor->SetFocus();
return true;
}

void ConsoleView::OnUpdate (wxView* sender, wxObject* param) {
auto frame = GetParentWindow<wxFrame>(GetFrame());
auto menubar = frame? frame->GetMenuBar() : nullptr;
if (!menubar) return;
menubar->Enable(wxID_REVERT_TO_SAVED, false);
menubar->Enable(wxID_FIND, false);
menubar->Enable(IDM_FINDNEXT, false);
menubar->Enable(IDM_FINDPREV, false);
menubar->Enable(wxID_REPLACE, false);
}

bool ConsoleView::ExecuteCommand (const wxString& cmd) {
println("Executing command: {}", U(cmd));
auto proc = wxProcess::Open(cmd, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE);
if (!proc) return false;
ReleaseCommand(false);
process = proc;
wxMBConv& conv = wxConvLocal; //wxConvUTF8;
liveAppender1 = std::make_unique<CommandLiveTextAppender>( *proc->GetInputStream(), editor, conv);
liveAppender2 = std::make_unique<CommandLiveTextAppender>( *proc->GetErrorStream(), editor, conv, liveAppender1.get());
liveSubmitter = std::make_unique<CommandLiveTextSubmitter>( *proc->GetOutputStream(), editor, conv, liveAppender1.get());
proc->Bind(wxEVT_END_PROCESS, &ConsoleView::OnProcessEnd, this);
return true;
}

void ConsoleView::OnProcessEnd (wxProcessEvent& e) {
println("Process exited with code {}", e.GetExitCode());
for (auto appender: { liveAppender1.get(), liveAppender2.get() }) static_cast<CommandLiveTextAppender*>(appender)->Finish();
process = nullptr;
ResetCommandStreams();
// Not processed: the process object deletes itself
e.Skip();
}

void ConsoleView::ResetCommandStreams () {
// They use the streams of the process, and the insertion point of the first one
liveSubmitter.reset();
liveAppender2.reset();
liveAppender1.reset();
}

// Read and forget the output of a process until its end: it would be blocked as soon as the pipes are full
static void DiscardOutput (wxProcess* proc) {
struct State {
std::atomic<bool> ended { false };
std::thread thread;
};
auto state = std::make_shared<State>();
// No more input can be given
proc->CloseOutput();
state->thread = std::thread([state=state.get(), in=proc->GetInputStream(), err=proc->GetErrorStream()](){
char buf[4096];
while (!state->ended) {
bool any = false;
for (auto stream: { in, err }) {
if (!stream->CanRead()) continue;
stream->Read(buf, sizeof(buf));
any = true;
}
if (!any) Sleep(20);
}});
proc->Bind(wxEVT_END_PROCESS, [state](wxProcessEvent& e){
state->ended = true;
state->thread.join();
e.Skip();
});
}

void ConsoleView::ReleaseCommand (bool kill) {
if (!process) return;
auto proc = process;
process = nullptr;
proc->Unbind(wxEVT_END_PROCESS, &ConsoleView::OnProcessEnd, this);
ResetCommandStreams();
if (kill) wxProcess::Kill(proc->GetPid(), wxSIGKILL, wxKILL_CHILDREN);
else DiscardOutput(proc);
}

ConsoleView::~ConsoleView () {
ReleaseCommand(false);
}

void ConsoleView::ClearConsole () {
if (liveAppender1) liveAppender1->GetInsertionPoint() = 0;
if (editor) editor->Clear();
}

void ConsoleView::MakeLuaConsole () {
liveAppender2.reset();
liveAppender1 = std::make_unique<LuaConsoleTextAppender>(this, editor);
liveSubmitter = std::make_unique<LuaConsoleTextSubmitter>(editor, liveAppender1.get());
wxString initialText = U(
APP_DISPLAY_NAME " " VERSION_STRING "\n"
APP_COPYRIGHT_INFO " " APP_VENDOR " (" APP_WEBSITE_URL ")\n"
) + LuaGetBanner() + "\n>>>";
liveAppender1->Append(initialText);
}

bool ConsoleView::OnMenuAction (wxCommandEvent& e) {
if (AbstractView::OnMenuAction(e)) return true;
size_t id = e.GetId();
switch(id){
default: return false;
}
return true;
}


