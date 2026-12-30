#ifndef _____AGENT_DIALOG_HPP
#define _____AGENT_DIALOG_HPP
#include "../common/wxUtils.hpp"
#include "nlohmann/json.hpp"
#include "AgentTranscript.hpp"
#include "AgentAttachment.hpp"
#include "AgentWebView.hpp"
#include "AgentConversationList.hpp"
#include <wx/timer.h>
#include<memory>
#include<vector>

class AgentDialog: public wxDialog, public AgentWebViewListener, public AgentConversationListListener {
private:
AgentConversationList* list = nullptr;
std::unique_ptr<AgentWebView> view;
wxTextCtrl* prompt = nullptr;
wxButton *sendButton = nullptr, *stopButton = nullptr, *attachButton = nullptr, *modelButton = nullptr, *effortButton = nullptr, *menuButton = nullptr;
wxWindow* lastFocus = nullptr; // Control which has the focus, or will have it again when the window becomes active
std::unique_ptr<struct AgentSession> session;
AgentTranscript transcript;
AgentAttachments attachments; // Will be sent with the next message
int pastedImages = 0; // To name them
wxTimer partialTimer; // Runs between two updates of the answer being received
bool answerStarted = false; // Announced once per exchange
wxString defaultTitle, customTitle;
wxString filePath; // File where the conversation is saved, empty if not saved yet
bool autoFile = false; // filePath was created by the automatic save, in the conversations directory
bool autoSaveErrorShown = false;
wxDateTime openedDate; // Date of the conversation when it was opened, for old files whose messages have no date

// Add an entry to the journal and show it
void AddEntry (const std::string& kind, const wxString& text, const wxString& stats = wxEmptyString, const std::string& reasoning = "", const nlohmann::json& attachments = nullptr);
// path: file where the conversation will be written
nlohmann::ordered_json BuildConversationData (const wxString& path);
bool WriteConversation (const wxString& path, bool automatic, wxString& error);
bool ExportText (const wxString& path);

// Answer being received
void ShowPartialAnswer ();
void OnText (const std::string& text, bool complete);

void InitShortcuts ();
void UpdateButtons ();
// Actions of shortcuts, buttons and menus. fromPage: asked while the page had the focus.
void DoAction (int id, bool fromPage = false);
void SendInput ();
// After a failure, the prompt can be corrected or sent again
void RestorePrompt (const wxString& text, const AgentAttachments& sent);
// Attachments of the next message
void AttachFiles (const wxArrayString& paths);
void ChooseAttachments ();
// Add files, or remove those already there
void ShowAttachMenu ();
void SayAttachments ();
// Attach the files or the image of the clipboard; false if it contains neither, or if it contains text
bool PasteAttachments ();
// Return a message if the reasoning level went back to the default, because the new model doesn't have it; empty otherwise
wxString SetModel (const std::string& model);
void SwitchPane (bool forward);
// entry: message concerned by the menu of the page, or NONE; page: also show the items about the page itself
void ShowMenu (wxWindow* win, const wxPoint& pos, bool page, size_t entry = AgentTranscript::NONE, const wxString& selection = wxEmptyString);
void CopyMessage (size_t entry);

void OnPageShortcut (int id) override;
void OnPageMenu (size_t entry, const wxString& selection, const wxPoint& pos) override;
void OnPageFocus () override;
void OnPageLeave (bool forward) override;
void OnPageCopy (size_t entry) override;

void UpdateList ();
void OnListOpen (const wxString& path, bool newWindow) override;
void OnListRename (const wxString& path, const wxString& title) override;
void OnListDelete (const wxString& path) override;

public:
AgentDialog (wxWindow* parent, const wxString& title, const struct AgentConfig& config, const wxString& root);
~AgentDialog ();
struct AgentSession* GetSession () { return session.get(); }
const wxString& GetRoot () const;
const wxString& GetFilePath () const { return filePath; }

void ShowAgent (bool focusPrompt = true);
bool IsBusy ();
// save: false to abandon the current conversation, when its file was deleted
void ClearAgent (bool save = true);
void Send (const wxString& prompt, const AgentAttachments& attachments = {});
void SendPrompt (const wxString& prompt, const AgentAttachments& attachments = {});
void ExecuteCommand (const wxString& name, const wxString& arg);
void ChangeModel (const wxString& name);
void ChangeEffort (const wxString& arg);
void ShowModelList ();
void ShowModelDialog ();
void ShowEffortDialog ();
// Ask the list of models again, even if it is in the cache
void RefreshModels ();
void CancelRequest ();
void UndoLastExchange (bool retry);
void SetCustomTitle (const wxString& title);
// Ctrl+S: in the current file if it was chosen by the user, otherwise as Save as
void SaveConversation ();
void SaveConversationAs ();
// After each change: saved in the current file, or in a new file of the conversations directory once there is a successful exchange
void AutoSave ();
// Ctrl+O: choose a saved conversation; it replaces this one if it has the same agent and root, otherwise it opens in a new window
void OpenConversation ();
// Replace the conversation by a saved one, already read and checked by ReadConversationFile
bool LoadConversation (const nlohmann::json& data, const wxString& path);
void CloseAgent ();

void OnCharHook (wxKeyEvent& e);
void OnClose (wxCloseEvent& e);
};

#endif
