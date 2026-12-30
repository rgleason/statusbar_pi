// Windows that do not block OpenCPN: see plugin_window.h

#include "plugin_window.h"

#include <memory>
#include <vector>

#include <wx/wx.h>
#include <wx/weakref.h>

#include "android_dialog.h"

#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>
#elif !defined(__OCPN__ANDROID__)
#include <dlfcn.h>
#endif

namespace {

// The header bar, to move the window with, stays in use
bool IsHeader(wxWindow* window) {
#ifdef OWN_TITLE_ROW
  return dynamic_cast<android_dialog::TitleRow*>(window) != NULL;
#else
  wxUnusedVar(window);
  return false;
#endif
}

#ifndef __OCPN__ANDROID__  // it uses none of the system's dialogs

bool IsAbove(wxWindow* window, wxWindow* below) {
  for (; window; window = window->GetParent())
    if (window == below) return true;
  return false;
}

// Asks the system's dialog above this window to close. False if there is none.
bool CancelSystemDialog(wxDialog* window) {
#ifdef __WXMSW__
  // It disables the window that it belongs to: this one, or one above it
  bool found = false;
  for (wxWindow* top : wxTopLevelWindows) {
    if (!IsAbove(top, window) || !top->GetHandle()) continue;
    const HWND handle = (HWND)top->GetHandle();
    if (::IsWindowEnabled(handle)) continue;
    const HWND dialog = ::GetWindow(handle, GW_ENABLEDPOPUP);
    if (!dialog || dialog == handle) continue;
    ::PostMessage(dialog, WM_COMMAND, IDCANCEL, 0);
    found = true;
  }
  return found;
#else
  for (wxWindow* top : wxTopLevelWindows) {
    wxDialog* dialog = wxDynamicCast(top, wxDialog);
    if (!dialog || !dialog->IsModal() || !IsAbove(dialog, window)) continue;
    dialog->EndModal(wxID_CANCEL);
    return true;
  }
  return false;
#endif
}

// From now on the code of the plugin is not removed from memory any more
void KeepLoaded() {
#ifdef __WXMSW__
  HMODULE module;
  ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&KeepLoaded), &module);
#else
  Dl_info info;
  if (dladdr(reinterpret_cast<void*>(&KeepLoaded), &info) && info.dli_fname)
    dlopen(info.dli_fname, RTLD_NOW | RTLD_NODELETE);
#endif
}

#endif

}  // namespace

void HideWindow(wxDialog* window) {
  window->Hide();
  // While its controls are deleted, Windows would give the focus from one to the
  // next, also to one that is half deleted
  wxWindow* focus = wxWindow::FindFocus();
  if (focus && wxGetTopLevelParent(focus) == window && window->GetParent())
    window->GetParent()->SetFocus();
}

void ShowAbove(wxDialog* dialog, std::function<void(bool)> closed) {
  wxWindow* parent = dialog->GetParent();
  auto disabled = std::make_shared<std::vector<wxWeakRef<wxWindow>>>();
  for (wxWindow* child : parent->GetChildren()) {
    if (child->IsTopLevel() || !child->IsThisEnabled() || IsHeader(child))
      continue;
    child->Disable();
    disabled->push_back(wxWeakRef<wxWindow>(child));
  }
  auto done = std::make_shared<bool>(false);
  auto finish = [dialog, disabled, done, closed](bool ok) {
    if (*done) return;
    *done = true;
    for (wxWeakRef<wxWindow>& child : *disabled)
      if (child) child->Enable();
    if (closed) closed(ok);
    HideWindow(dialog);
    dialog->Destroy();
  };
  dialog->Bind(wxEVT_BUTTON, [finish](wxCommandEvent&) { finish(true); },
               wxID_OK);
  dialog->Bind(wxEVT_BUTTON, [finish](wxCommandEvent&) { finish(false); },
               wxID_CANCEL);
  dialog->Bind(wxEVT_CLOSE_WINDOW,
               [finish](wxCloseEvent&) { finish(false); });
  dialog->Show();
  dialog->Raise();
}

bool DeleteNow(wxDialog* window) {
  if (!window) return true;
  if (wxWindow* holder = wxWindow::GetCapture())
    if (wxGetTopLevelParent(holder) == window ||
        wxGetTopLevelParent(holder)->GetParent() == window)
      holder->ReleaseMouse();
#ifndef __OCPN__ANDROID__
  if (CancelSystemDialog(window)) {
    KeepLoaded();
    window->Hide();
    return false;
  }
#endif
  HideWindow(window);
  delete window;
  return true;
}
