#ifndef _____AGENT_WEBVIEW_TEST_HPP
#define _____AGENT_WEBVIEW_TEST_HPP
#include "../common/wxUtils.hpp"

#ifdef DEBUG
// Throwaway dialog, debug builds only: checks how a web view and native controls live together in the same window with screen readers.
// See notes-agents.md, "Vue web pour les messages".
void OpenAgentWebViewTest (wxWindow* parent, bool edge);
#endif

#endif
