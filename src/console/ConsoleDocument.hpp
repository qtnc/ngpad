#ifndef _____CONSOLE_DOCUMENT_HPP
#define _____CONSOLE_DOCUMENT_HPP
#include "../app/AbstractDocument.hpp"

class ConsoleDocument: public AbstractDocument {
public:
wxTextCtrlIface* GetEditor () const;

void Modify (bool modified = true) override;

bool OnMenuAction (wxCommandEvent& e) override;
bool OnNewDocument () override;
bool DoOpenDocument (const wxString& filename) override;
bool DoSaveDocument (const wxString& filename) override;
// Called before closing: ask what to do with the command if it is still running
bool OnSaveModified () override;
// The closing can't be refused, for example when Windows shuts down: stop the command without asking
void OnSaveBeforeForceClose () override;

bool DoQuickJump (const wxString& cmd) override;

void AddSpecificMenus (wxMenuBar* menubar) override;
void AddSpecificTools (wxToolBar* toolbar) override;

void ClearConsole ();
bool ExecuteCommand (const wxString& command);

friend class ConsoleView;
friend class ConsoleEditor;

wxDECLARE_DYNAMIC_CLASS(ConsoleDocument);
};

#endif
