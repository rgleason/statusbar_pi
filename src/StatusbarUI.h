// The Preferences dialog of the status bar. Not generated: StatusBar.fbp is
// older and no longer matches it.

#ifndef STATUSBAR_UI_H_
#define STATUSBAR_UI_H_

#include <functional>

#include <wx/wx.h>
#include <wx/clrpicker.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>

#include "touch_controls.h"

#ifdef OWN_TITLE_ROW
// Android: controls for a finger, which send the same events
typedef android_dialog::ColourButton ColourControl;
typedef android_dialog::TouchSlider SliderControl;
typedef android_dialog::TouchNumber NumberControl;
#else
typedef wxColourPickerCtrl ColourControl;
typedef wxSlider SliderControl;
typedef wxSpinCtrl NumberControl;
#endif

class StatusbarPrefsDialogBase : public wxDialog {
public:
  explicit StatusbarPrefsDialogBase(wxWindow* parent);

protected:
  // Any setting was changed
  virtual void OnChanged() = 0;
  virtual void OnFont() = 0;
  virtual void OnBuiltinString(int selection) = 0;
  virtual void OnDisplayStringInfo() = 0;
  virtual void OnAboutAuthor() = 0;

  // Call when the settings are in the dialog: sizes and colours for the screen
  void SetUp();
  // Call when OpenCPN has changed between day, dusk and night
  void SetSchemeColours();

  ColourControl* m_colourPicker;
  SliderControl* m_sTransparency;
  ColourControl* m_colourPickerBG;
  SliderControl* m_sTransparencyBG;
  NumberControl* m_sXPosition;
  NumberControl* m_sYPosition;
  wxChoice* m_cLayout;  // 0 horizontal, 1 vertical
  wxChoice* m_cBuiltinString;
  wxTextCtrl* m_tDisplayString;

private:
#ifdef OWN_TITLE_ROW
  android_dialog::ScrolledPage* m_page;
  android_dialog::TitleRow* m_titleRow;
#endif
};

#endif  // STATUSBAR_UI_H_
