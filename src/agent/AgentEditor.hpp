#ifndef _____AGENT_EDITOR_HPP
#define _____AGENT_EDITOR_HPP
#include "../common/wxUtils.hpp"
#include "nlohmann/json.hpp"
#include<memory>
#include<vector>

class AgentEditor: public wxTextCtrl {
private:
struct MessageMark { long headerStart, contentStart; };

class AgentDialog* dialog;
int inputInsertionPoint;
std::vector<MessageMark> messageMarks;
std::vector<long> entryStarts; // Position where each entry of the journal (AgentTranscript) starts

void WriteHeader (const wxString& header);
void WritePromptInvite ();
void WritePrompt (const wxString& text);
void WriteAnswer (const wxString& answer, const wxString& stats);
void WriteError (const wxString& error);
void WriteInfo (const wxString& info);
void WriteToolCall (const wxString& text);
long GetCurrentMessageStart ();
long GetMessageContentEnd (size_t index);

public:
AgentEditor (AgentDialog* dialog, wxWindow* parent, int id, const wxString& text, const wxPoint& pos, const wxSize& size, long flags);

bool IsEditableAtInsertionPoint (bool bs = false);
int GetInputInsertionPoint () { return inputInsertionPoint; }
void SetInputInsertionPoint (int i) { inputInsertionPoint=i; }
// Entries of the journal must be shown in order, each one once. A prompt typed here is already shown when it is sent.
void ShowEntry (const nlohmann::json& entry);
// Replace everything by the given entries
void ShowTranscript (const nlohmann::json& entries);
// Remove the entry of the given number and all the following ones
void TruncateFrom (size_t index);
void Reset ();
bool MoveToPreviousMessage (bool select);
bool MoveToNextMessage (bool select);

void OnChar  (wxKeyEvent& e);
void OnCharHook (wxKeyEvent& e);
void OnCut (wxClipboardTextEvent& e);
void OnPaste (wxClipboardTextEvent& e);
bool OnEnter ();
void OnShiftEnter ();
void OnCtrlEnter ();
bool OnBackspace ();
bool OnDelete ();

friend class AgentDialog;
};

#endif
