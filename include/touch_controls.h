// Controls and dialogs for Android that are large enough for a finger: a
// slider, a number with - and + buttons, a colour picker and a font dialog.
//
// They send the same events as wxSlider, wxSpinCtrl and wxColourPickerCtrl, and
// have the same functions as far as the plugin uses them. See android_dialog.h
// for OWN_TITLE_ROW, which also brings them to a desktop, for a test.

#ifndef TOUCH_CONTROLS_H_
#define TOUCH_CONTROLS_H_

#include "android_dialog.h"

#ifdef OWN_TITLE_ROW

#include <wx/wx.h>
#include <wx/timer.h>

namespace android_dialog {

// Sends wxEVT_SLIDER
class TouchSlider : public TouchControl {
public:
  TouchSlider(wxWindow* parent, wxWindowID id, int value, int min, int max);
  int GetValue() const { return m_value; }
  void SetValue(int value);  // sends no event

private:
  void MoveTo(int x);
  int KnobWidth() const;
  void OnPaint(wxPaintEvent& event);

  int m_value, m_min, m_max;
  int m_start;  // x of the finger when it was put down
};

// A number that can be typed, with a - and a + button at its sides. A button
// that is held down goes on counting, faster and faster. Sends wxEVT_SPINCTRL.
class TouchNumber : public TouchControl {
public:
  TouchNumber(wxWindow* parent, wxWindowID id, int value, int min, int max);
  int GetValue() const { return m_value; }
  void SetValue(int value);  // sends no event

private:
  class Button;

  void Press(int direction);
  void Release();
  void Step();
  void Changed();

  wxTextCtrl* m_text;
  Button* m_less;
  Button* m_more;
  wxTimer m_timer;
  wxLongLong m_released;
  int m_value, m_min, m_max;
  int m_direction;
  int m_repeats;
};

// Shows a colour, and opens a ColourDialog when it is tapped. Sends
// wxEVT_COLOURPICKER_CHANGED.
class ColourButton : public TouchControl {
public:
  // title: of the dialog
  ColourButton(wxWindow* parent, wxWindowID id, const wxString& title);
  wxColour GetColour() const { return m_colour; }
  void SetColour(const wxColour& colour);  // sends no event

private:
  void Choose();
  void OnPaint(wxPaintEvent& event);

  wxString m_title;
  wxColour m_colour;
};

// Choose a colour: tap one of the usual colours, or move a finger over the
// field with all of them, and set the brightness.
class ColourDialog : public wxDialog {
public:
  ColourDialog(wxWindow* parent, const wxString& title, const wxColour& colour);
  wxColour GetColour() const { return m_colour; }

private:
  class Field;
  class Palette;
  class Preview;

  void SetColour(const wxColour& colour);
  void Compute();  // the colour from the three values
  void Changed();

  double m_hue, m_saturation, m_brightness;  // 0 to 1
  wxColour m_before, m_colour;
  Field* m_field;
  TouchSlider* m_slider;
  Preview* m_preview;
};

// Choose face, size and style of a font
class FontDialog : public wxDialog {
public:
  FontDialog(wxWindow* parent, const wxFont& font, int minSize, int maxSize);
  wxFont GetSelectedFont() const;

private:
  class Preview;

  wxArrayString m_faces;
  TouchList* m_face;
  TouchNumber* m_size;
  wxChoice* m_style;
  Preview* m_preview;
};

// A long text that scrolls
void ShowText(wxWindow* parent, const wxString& title, const wxString& text);

}  // namespace android_dialog

#endif  // OWN_TITLE_ROW

#endif  // TOUCH_CONTROLS_H_
