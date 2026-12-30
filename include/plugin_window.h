// Windows of the plugin that do not block OpenCPN.
//
// OpenCPN unloads a plugin at once when it is disabled, or when OpenCPN is
// closed. With a modal dialog open the plugin's code would then still be
// running, and OpenCPN would crash. So no dialog of the plugin is modal: they
// belong to each other, and all are gone when the first of them is deleted.

#ifndef PLUGIN_WINDOW_H_
#define PLUGIN_WINDOW_H_

#include <functional>

#include <wx/dialog.h>

// Shows a dialog that was made with new, above its parent. Until it is closed the
// controls of the parent cannot be used. closed: called with true for OK, and with
// false for Cancel and the X, while the dialog still exists.
void ShowAbove(wxDialog* dialog, std::function<void(bool)> closed =
                                     std::function<void(bool)>());

// Hides a window that will be deleted, and gives the focus to its parent
void HideWindow(wxDialog* window);

// Deletes a window and all that is above it. Returns false if one of the system's
// own dialogs is open above it, for a font or a colour. These are always modal:
// then the window is only hidden, the dialog is cancelled, and the plugin's code
// stays in memory, as the dialog returns to it later.
bool DeleteNow(wxDialog* window);

#endif  // PLUGIN_WINDOW_H_
