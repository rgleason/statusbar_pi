// Controls and dialogs for a finger: see touch_controls.h

#include "touch_controls.h"

#ifdef OWN_TITLE_ROW

#include <wx/clrpicker.h>
#include <wx/fontenum.h>
#include <wx/spinctrl.h>

#include "ocpn_plugin.h"
#include "plugin_window.h"

namespace android_dialog {

namespace {

// Fills the control with the colour of the dialog, for the corners and edges
void Clear(wxDC& dc, const wxSize& size, const Colours& c) {
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(c.back));
  dc.DrawRectangle(0, 0, size.x, size.y);
}

int LineWidth() { return wxMax(1, LineHeight() / 12); }

wxColour Edge(const Colours& c) { return Mix(c.back, c.text, 0.5); }

void SetDialogFont(wxDC& dc) {
  const wxFont* font = GetOCPNScaledFont_PlugIn("Dialog", 0);
  if (font && font->IsOk()) dc.SetFont(*font);
}

wxStaticText* Label(wxWindow* parent, const wxString& text) {
  return new wxStaticText(parent, wxID_ANY, text);
}

// OK and Cancel, which SetUpDialog moves to the line of the resize corner
void AddButtons(wxDialog* dialog, wxSizer* sizer, bool cancel) {
  wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
  buttons->AddButton(new wxButton(dialog, wxID_OK));
  if (cancel) buttons->AddButton(new wxButton(dialog, wxID_CANCEL));
  buttons->Realize();
  sizer->Add(buttons, 0, wxEXPAND);
}

}  // namespace

// ---------------------------------------------------------------- TouchSlider

TouchSlider::TouchSlider(wxWindow* parent, wxWindowID id, int value, int min,
                         int max)
    : TouchControl(parent, id), m_value(value), m_min(min), m_max(max),
      m_start(0) {
  const int h = LineHeight();
  SetMinSize(wxSize(9 * h / 2, 7 * h / 5));
  Bind(wxEVT_PAINT, &TouchSlider::OnPaint, this);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    Refresh();
  });
  OnDrag(
      this,
      [this](const wxPoint& at) {
        m_start = ScreenToClient(at).x;
        MoveTo(m_start);
      },
      [this](const wxPoint& by) { MoveTo(m_start + by.x); }, []() {});
}

int TouchSlider::KnobWidth() const { return 4 * LineHeight() / 5; }

void TouchSlider::SetValue(int value) {
  value = wxMax(m_min, wxMin(value, m_max));
  if (value == m_value) return;
  m_value = value;
  RepaintNow(this);
}

void TouchSlider::MoveTo(int x) {
  const int knob = KnobWidth(), way = GetClientSize().x - knob;
  if (way <= 0) return;
  const int before = m_value;
  SetValue(m_min + wxRound((double)(x - knob / 2) * (m_max - m_min) / way));
  if (m_value == before) return;
  wxCommandEvent event(wxEVT_SLIDER, GetId());
  event.SetEventObject(this);
  event.SetInt(m_value);
  ProcessWindowEvent(event);
}

void TouchSlider::OnPaint(wxPaintEvent&) {
  wxPaintDC dc(this);
  const Colours c = OpenCPNColours();
  const wxSize size = GetClientSize();
  Clear(dc, size, c);
  const int h = LineHeight(), knob = KnobWidth(), groove = wxMax(3, h / 4);
  const int x = (int)((double)(size.x - knob) * (m_value - m_min) /
                      wxMax(1, m_max - m_min));
  dc.SetBrush(wxBrush(Mix(c.back, c.text, 0.35)));
  dc.DrawRoundedRectangle(0, (size.y - groove) / 2, size.x, groove, groove / 2);
  dc.SetBrush(wxBrush(wxColour(0, 0x78, 0xd7)));
  dc.DrawRoundedRectangle(0, (size.y - groove) / 2, x + knob / 2, groove,
                          groove / 2);
  const int height = wxMin(size.y, 6 * h / 5);
  dc.SetBrush(wxBrush(Mix(c.back, c.text, 0.75)));
  dc.DrawRoundedRectangle(x, (size.y - height) / 2, knob, height, h / 4);
}

// ---------------------------------------------------------------- TouchNumber

class TouchNumber::Button : public TouchControl {
public:
  Button(TouchNumber* parent, int direction)
      : TouchControl(parent, wxID_ANY), m_direction(direction),
        m_pressed(false) {
    const int h = LineHeight();
    SetMinSize(wxSize(2 * h, 8 * h / 5));
    Bind(wxEVT_PAINT, &Button::OnPaint, this);
    OnDrag(
        this,
        [this, parent](const wxPoint&) {
          SetPressed(true);
          parent->Press(m_direction);
        },
        [](const wxPoint&) {},
        [this, parent]() {
          parent->Release();
          SetPressed(false);
        });
  }

private:
  void SetPressed(bool pressed) {
    m_pressed = pressed;
    RepaintNow(this);
  }

  // The - or + is drawn: the characters are small in many fonts
  void OnPaint(wxPaintEvent&) {
    wxPaintDC dc(this);
    const Colours c = OpenCPNColours();
    const wxSize size = GetClientSize();
    Clear(dc, size, c);
    const int h = LineHeight(), line = LineWidth();
    dc.SetPen(wxPen(Edge(c), line));
    dc.SetBrush(wxBrush(Mix(c.field, c.text, m_pressed ? 0.35 : 0.1)));
    dc.DrawRoundedRectangle(line / 2, line / 2, size.x - line, size.y - line,
                            h / 4);
    const int length = 4 * h / 5, thick = wxMax(2, h / 6);
    const wxPoint middle(size.x / 2, size.y / 2);
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(c.text));
    dc.DrawRectangle(middle.x - length / 2, middle.y - thick / 2, length,
                     thick);
    if (m_direction > 0)
      dc.DrawRectangle(middle.x - thick / 2, middle.y - length / 2, thick,
                       length);
  }

  int m_direction;
  bool m_pressed;
};

TouchNumber::TouchNumber(wxWindow* parent, wxWindowID id, int value, int min,
                         int max)
    : TouchControl(parent, id), m_released(0), m_value(value), m_min(min),
      m_max(max), m_direction(0), m_repeats(0) {
  const int h = LineHeight();
  m_less = new Button(this, -1);
  m_text = new wxTextCtrl(this, wxID_ANY, wxString::Format("%d", value),
                          wxDefaultPosition, wxDefaultSize, wxTE_CENTRE);
  // Room for the longest number
  const int width = wxMax(TextSize(wxString::Format("%d", min)).x,
                          TextSize(wxString::Format("%d", max)).x);
  m_text->SetMinSize(wxSize(width + h, 8 * h / 5));
  m_more = new Button(this, 1);
  wxBoxSizer* sizer = new wxBoxSizer(wxHORIZONTAL);
  sizer->Add(m_less, 0, wxEXPAND);
  sizer->Add(m_text, 1, wxEXPAND | wxLEFT | wxRIGHT, wxMax(2, h / 6));
  sizer->Add(m_more, 0, wxEXPAND);
  SetSizer(sizer);
  SetMinSize(sizer->CalcMin());

  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    wxPaintDC dc(this);
    Clear(dc, GetClientSize(), OpenCPNColours());
  });
  m_text->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    // While it is being typed the number can be incomplete
    long typed;
    if (!m_text->GetValue().ToLong(&typed) || typed < m_min || typed > m_max ||
        typed == m_value)
      return;
    m_value = (int)typed;
    Changed();
  });
  m_text->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
    event.Skip();
    // Show what is used, if what was typed is not a possible number
    long typed;
    if (!m_text->GetValue().ToLong(&typed) || typed != m_value)
      SetValue(m_value);
  });
  m_timer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    m_repeats++;
    Step();
    if (m_repeats == 1) m_timer.Start(90);
  });
}

void TouchNumber::SetValue(int value) {
  m_value = wxMax(m_min, wxMin(value, m_max));
  m_text->ChangeValue(wxString::Format("%d", m_value));
}

void TouchNumber::Press(int direction) {
  m_timer.Stop();
  // One touch can arrive twice, as a touch and as a mouse click
  if (wxGetLocalTimeMillis() - m_released < 100) return;
  m_direction = direction;
  m_repeats = 0;
  Step();
  m_timer.StartOnce(450);
}

void TouchNumber::Release() {
  m_timer.Stop();
  m_released = wxGetLocalTimeMillis();
}

void TouchNumber::Step() {
  const int by = m_repeats < 10 ? 1 : m_repeats < 30 ? 5 : 25;
  const int before = m_value;
  SetValue(m_value + m_direction * by);
  if (m_value == before) return;
  RepaintNow(m_text);
  Changed();
}

void TouchNumber::Changed() {
  wxSpinEvent event(wxEVT_SPINCTRL, GetId());
  event.SetEventObject(this);
  event.SetPosition(m_value);
  ProcessWindowEvent(event);
}

// --------------------------------------------------------------- ColourButton

ColourButton::ColourButton(wxWindow* parent, wxWindowID id,
                           const wxString& title)
    : TouchControl(parent, id), m_title(title), m_colour(*wxBLACK) {
  const int h = LineHeight();
  SetMinSize(wxSize(5 * h / 2, 8 * h / 5));
  Bind(wxEVT_PAINT, &ColourButton::OnPaint, this);
  // Later, not inside the handler of the touch: the dialog has its own events
  OnTap(this, [this]() { CallAfter([this]() { Choose(); }); });
}

void ColourButton::SetColour(const wxColour& colour) {
  // The transparency has its own slider
  m_colour.Set(colour.Red(), colour.Green(), colour.Blue());
  RepaintNow(this);
}

void ColourButton::Choose() {
  ColourDialog* dialog =
      new ColourDialog(wxGetTopLevelParent(this), m_title, m_colour);
  ShowAbove(dialog, [this, dialog](bool ok) {
    if (!ok || dialog->GetColour() == m_colour) return;
    SetColour(dialog->GetColour());
    wxColourPickerEvent event(this, GetId(), m_colour);
    ProcessWindowEvent(event);
  });
}

// The colour, and an arrow that shows that there is something to choose
void ColourButton::OnPaint(wxPaintEvent&) {
  wxPaintDC dc(this);
  const Colours c = OpenCPNColours();
  const wxSize size = GetClientSize();
  Clear(dc, size, c);
  const int h = LineHeight(), line = LineWidth();
  dc.SetPen(wxPen(Edge(c), line));
  dc.SetBrush(wxBrush(m_colour));
  dc.DrawRoundedRectangle(line / 2, line / 2, size.x - line, size.y - line,
                          h / 4);
  const int arrow = 2 * h / 5;
  const wxPoint tip(size.x - 4 * h / 5, (size.y + arrow) / 2);
  const wxPoint points[] = {tip, wxPoint(tip.x - arrow, tip.y - arrow),
                            wxPoint(tip.x + arrow, tip.y - arrow)};
  const int light =
      299 * m_colour.Red() + 587 * m_colour.Green() + 114 * m_colour.Blue();
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(light > 128000 ? *wxBLACK_BRUSH : *wxWHITE_BRUSH);
  dc.DrawPolygon(3, points);
}

// --------------------------------------------------------------- ColourDialog

namespace {

wxColour FromHSV(double hue, double saturation, double brightness) {
  const wxImage::RGBValue rgb =
      wxImage::HSVtoRGB(wxImage::HSVValue(hue, saturation, brightness));
  return wxColour(rgb.red, rgb.green, rgb.blue);
}

}  // namespace

// All colours of one brightness: the hue from left to right, from strong at the
// top to white or grey at the bottom
class ColourDialog::Field : public TouchControl {
public:
  Field(wxWindow* parent, ColourDialog* dialog)
      : TouchControl(parent, wxID_ANY), m_dialog(dialog), m_shown(-1) {
    const int h = LineHeight();
    SetMinSize(wxSize(16 * h, 6 * h));
    Bind(wxEVT_PAINT, &Field::OnPaint, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
      event.Skip();
      Refresh();
    });
    OnDrag(
        this,
        [this](const wxPoint& at) {
          m_start = ScreenToClient(at);
          MoveTo(m_start);
        },
        [this](const wxPoint& by) { MoveTo(m_start + by); }, []() {});
  }

private:
  void MoveTo(const wxPoint& at) {
    const wxSize size = GetClientSize();
    if (size.x < 2 || size.y < 2) return;
    const double x = (double)at.x / (size.x - 1);
    const double y = (double)at.y / (size.y - 1);
    m_dialog->m_hue = wxMax(0.0, wxMin(x, 1.0));
    m_dialog->m_saturation = 1 - wxMax(0.0, wxMin(y, 1.0));
    // In the dark all colours are the same black
    if (m_dialog->m_brightness < 0.05) {
      m_dialog->m_brightness = 1;
      m_dialog->m_slider->SetValue(100);
    }
    m_dialog->Compute();
  }

  void OnPaint(wxPaintEvent&) {
    wxPaintDC dc(this);
    const wxSize size = GetClientSize();
    if (size.x < 2 || size.y < 2) return;
    if (m_shown != m_dialog->m_brightness || !m_bitmap.IsOk() ||
        m_bitmap.GetWidth() != size.x || m_bitmap.GetHeight() != size.y) {
      m_shown = m_dialog->m_brightness;
      // Computed small and then enlarged, so that a slow phone can follow the
      // finger
      const int w = 97, h = 33;
      wxImage image(w, h);
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          const wxColour colour =
              FromHSV((double)x / (w - 1), 1 - (double)y / (h - 1), m_shown);
          image.SetRGB(x, y, colour.Red(), colour.Green(), colour.Blue());
        }
      m_bitmap =
          wxBitmap(image.Scale(size.x, size.y, wxIMAGE_QUALITY_BILINEAR));
    }
    dc.DrawBitmap(m_bitmap, 0, 0);
    // A ring around the colour that is chosen
    const int x = wxRound(m_dialog->m_hue * (size.x - 1));
    const int y = wxRound((1 - m_dialog->m_saturation) * (size.y - 1));
    const int radius = LineHeight() / 2, line = wxMax(2, 2 * LineWidth());
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.SetPen(wxPen(*wxBLACK, line));
    dc.DrawCircle(x, y, radius + line);
    dc.SetPen(wxPen(*wxWHITE, line));
    dc.DrawCircle(x, y, radius);
  }

  ColourDialog* m_dialog;
  double m_shown;  // brightness of the bitmap
  wxBitmap m_bitmap;
  wxPoint m_start;
};

// The usual colours, to choose one with a tap
class ColourDialog::Palette : public TouchControl {
public:
  Palette(wxWindow* parent, ColourDialog* dialog)
      : TouchControl(parent, wxID_ANY) {
    const int h = LineHeight();
    SetMinSize(wxSize(kColumns * 2 * h, kRows * 2 * h));
    Bind(wxEVT_PAINT, &Palette::OnPaint, this);
    auto at = std::make_shared<wxPoint>();
    OnDrag(
        this,
        [this, dialog](const wxPoint& finger) {
          const wxPoint pos = ScreenToClient(finger);
          const wxSize size = GetClientSize();
          if (size.x < kColumns || size.y < kRows) return;
          const int column = pos.x * kColumns / size.x;
          const int row = pos.y * kRows / size.y;
          if (column >= 0 && column < kColumns && row >= 0 && row < kRows)
            dialog->SetColour(Get(row, column));
        },
        [](const wxPoint&) {}, []() {});
  }

private:
  static const int kColumns = 8, kRows = 3;

  static wxColour Get(int row, int column) {
    static const unsigned long colours[kRows][kColumns] = {
        {0x000000, 0x404040, 0x808080, 0xc0c0c0, 0xffffff, 0x800000, 0x804000,
         0x808000},
        {0xff0000, 0xff8000, 0xffff00, 0x38e41c, 0x00ffff, 0x0080ff, 0x0000ff,
         0xff00ff},
        {0x400000, 0x004000, 0x008000, 0x008080, 0x000040, 0x000080, 0x320067,
         0x800080}};
    const unsigned long rgb = colours[row][column];
    return wxColour((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
  }

  void OnPaint(wxPaintEvent&) {
    wxPaintDC dc(this);
    const Colours c = OpenCPNColours();
    const wxSize size = GetClientSize();
    Clear(dc, size, c);
    const int gap = wxMax(1, LineHeight() / 10);
    dc.SetPen(wxPen(Edge(c), LineWidth()));
    for (int row = 0; row < kRows; row++)
      for (int column = 0; column < kColumns; column++) {
        const int x = column * size.x / kColumns;
        const int y = row * size.y / kRows;
        dc.SetBrush(wxBrush(Get(row, column)));
        dc.DrawRectangle(x + gap, y + gap,
                         (column + 1) * size.x / kColumns - x - 2 * gap,
                         (row + 1) * size.y / kRows - y - 2 * gap);
      }
  }
};

// The colour as it was, and as it is chosen now
class ColourDialog::Preview : public TouchControl {
public:
  Preview(wxWindow* parent, const ColourDialog* dialog)
      : TouchControl(parent, wxID_ANY) {
    SetMinSize(wxSize(8 * LineHeight(), 3 * LineHeight() / 2));
    Bind(wxEVT_PAINT, [this, dialog](wxPaintEvent&) {
      wxPaintDC dc(this);
      const Colours c = OpenCPNColours();
      const wxSize size = GetClientSize();
      Clear(dc, size, c);
      dc.SetPen(wxPen(Edge(c), LineWidth()));
      dc.SetBrush(wxBrush(dialog->m_before));
      dc.DrawRectangle(0, 0, size.x / 2, size.y);
      dc.SetBrush(wxBrush(dialog->GetColour()));
      dc.DrawRectangle(size.x / 2, 0, size.x - size.x / 2, size.y);
    });
  }
};

ColourDialog::ColourDialog(wxWindow* parent, const wxString& title,
                           const wxColour& colour)
    : wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_hue(0), m_saturation(0), m_brightness(0), m_before(colour),
      m_colour(colour), m_field(NULL), m_slider(NULL), m_preview(NULL) {
  const int gap = wxMax(2, LineHeight() / 3);
  ScrolledPage* page = new ScrolledPage(this);
  wxWindow* in = page->Contents();
  wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
  m_preview = new Preview(in, this);
  sizer->Add(m_preview, 0, wxEXPAND | wxALL, gap);
  sizer->Add(new Palette(in, this), 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
  m_field = new Field(in, this);
  sizer->Add(m_field, 1, wxEXPAND | wxALL, gap);
  wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(Label(in, _("Brightness")), 0, wxALIGN_CENTER_VERTICAL);
  m_slider = new TouchSlider(in, wxID_ANY, 0, 0, 100);
  row->Add(m_slider, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
  sizer->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  in->SetSizer(sizer);

  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(page, 1, wxEXPAND);
  AddButtons(this, outer, true);
  SetSizer(outer);

  SetColour(colour);
  m_slider->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) {
    m_brightness = m_slider->GetValue() / 100.0;
    Compute();
  });
  SetUpDialog(this, std::vector<ScrolledPage*>(1, page));
}

void ColourDialog::Compute() {
  m_colour = FromHSV(m_hue, m_saturation, m_brightness);
  Changed();
}

void ColourDialog::SetColour(const wxColour& colour) {
  const wxImage::HSVValue hsv = wxImage::RGBtoHSV(
      wxImage::RGBValue(colour.Red(), colour.Green(), colour.Blue()));
  // Greys have no hue, and black has no saturation: leave the ring there
  if (hsv.saturation > 0) m_hue = hsv.hue;
  if (hsv.value > 0) m_saturation = hsv.saturation;
  m_brightness = hsv.value;
  m_slider->SetValue(wxRound(m_brightness * 100));
  m_colour = colour;  // exactly, without rounding
  Changed();
}

void ColourDialog::Changed() {
  RepaintNow(m_field);
  RepaintNow(m_preview);
}

// ----------------------------------------------------------------- FontDialog

class FontDialog::Preview : public TouchControl {
public:
  Preview(wxWindow* parent, const FontDialog* dialog)
      : TouchControl(parent, wxID_ANY) {
    SetMinSize(wxSize(12 * LineHeight(), 4 * LineHeight()));
    Bind(wxEVT_PAINT, [this, dialog](wxPaintEvent&) {
      wxPaintDC dc(this);
      const Colours c = OpenCPNColours();
      const wxSize size = GetClientSize();
      Clear(dc, size, c);
      dc.SetPen(wxPen(Edge(c), LineWidth()));
      dc.SetBrush(wxBrush(c.field));
      dc.DrawRectangle(0, 0, size.x, size.y);
      dc.SetFont(dialog->GetSelectedFont());
      dc.SetBackgroundMode(wxTRANSPARENT);
      dc.SetTextForeground(c.text);
      const wxString text = wxString::FromUTF8("Ship 47 12.3456 N 285\xC2\xB0");
      const wxSize extent = dc.GetTextExtent(text);
      dc.DrawText(text, LineHeight() / 2, (size.y - extent.y) / 2);
    });
  }
};

FontDialog::FontDialog(wxWindow* parent, const wxFont& font, int minSize,
                       int maxSize)
    : wxDialog(parent, wxID_ANY, _("Font"), wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
  const int h = LineHeight(), gap = wxMax(2, h / 3);
  ScrolledPage* page = new ScrolledPage(this);
  wxWindow* in = page->Contents();
  wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);

  // First the face of OpenCPN's dialogs, then all that the system has
  wxArrayString names = wxFontEnumerator::GetFacenames();
  names.Sort([](const wxString& a, const wxString& b) {
    return a.CmpNoCase(b);
  });
  m_faces.Add(FontFace());
  for (size_t i = 0; i < names.GetCount(); i++)
    if (!names[i].IsEmpty() && names[i][0] != '@' && names[i][0] != '.' &&
        (i == 0 || names[i] != names[i - 1]))
      m_faces.Add(names[i]);
  m_face = new TouchList(in, wxID_ANY, wxDefaultPosition,
                         wxSize(16 * h, 6 * h * 8 / 5), 0);
  long selected = 0;
  for (size_t i = 1; i < m_faces.GetCount() && !selected; i++)
    if (m_faces[i].CmpNoCase(font.GetFaceName()) == 0) selected = (long)i;
  wxArrayString shown = m_faces;
  shown[0] = _("Default");
  m_face->SetNames(shown);
  sizer->Add(m_face, 1, wxEXPAND | wxALL, gap);

  wxFlexGridSizer* grid = new wxFlexGridSizer(2, gap, gap);
  const int points = font.GetPointSize() > 0 ? font.GetPointSize() : minSize;
  grid->Add(Label(in, _("Size")), 0, wxALIGN_CENTER_VERTICAL);
  m_size = new TouchNumber(in, wxID_ANY, points, minSize, maxSize);
  grid->Add(m_size);
  grid->Add(Label(in, _("Style")), 0, wxALIGN_CENTER_VERTICAL);
  m_style = new wxChoice(in, wxID_ANY);
  m_style->Append(_("Normal"));
  m_style->Append(_("Bold"));
  m_style->Append(_("Italic"));
  m_style->Append(_("Bold italic"));
  m_style->SetSelection((font.GetWeight() >= wxFONTWEIGHT_BOLD ? 1 : 0) +
                        (font.GetStyle() != wxFONTSTYLE_NORMAL ? 2 : 0));
  grid->Add(m_style);
  sizer->Add(grid, 0, wxLEFT | wxRIGHT, gap);

  m_preview = new Preview(in, this);
  sizer->Add(m_preview, 0, wxEXPAND | wxALL, gap);
  in->SetSizer(sizer);

  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(page, 1, wxEXPAND);
  AddButtons(this, outer, true);
  SetSizer(outer);

  m_face->Bind(wxEVT_LIST_ITEM_SELECTED,
               [this](wxListEvent&) { RepaintNow(m_preview); });
  m_size->Bind(wxEVT_SPINCTRL,
               [this](wxSpinEvent&) { RepaintNow(m_preview); });
  m_style->Bind(wxEVT_CHOICE,
                [this](wxCommandEvent&) { RepaintNow(m_preview); });

  std::vector<ScrolledPage*> pages;
  pages.push_back(page);
  pages.push_back(m_face);
  SetUpDialog(this, pages);
  // Now that the list has its size, so that the face is scrolled into view
  m_face->SetItemState(selected, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
}

wxFont FontDialog::GetSelectedFont() const {
  const long face =
      wxMax(0L, m_face->GetNextItem(-1, 0, wxLIST_STATE_SELECTED));
  const int style = wxMax(0, m_style->GetSelection());
  return wxFont(m_size->GetValue(), wxFONTFAMILY_SWISS,
                style & 2 ? wxFONTSTYLE_ITALIC : wxFONTSTYLE_NORMAL,
                style & 1 ? wxFONTWEIGHT_BOLD : wxFONTWEIGHT_NORMAL, false,
                m_faces[face]);
}

// ------------------------------------------------------------------- ShowText

void ShowText(wxWindow* parent, const wxString& title, const wxString& text) {
  wxDialog* dialog =
      new wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
                   wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  ScrolledPage* page = new ScrolledPage(dialog);
  wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(Label(page->Contents(), text), 0, wxALL, LineHeight() / 2);
  page->Contents()->SetSizer(sizer);
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(page, 1, wxEXPAND);
  AddButtons(dialog, outer, false);
  dialog->SetSizer(outer);
  SetUpDialog(dialog, std::vector<ScrolledPage*>(1, page));
  ShowAbove(dialog);
}

}  // namespace android_dialog

#endif  // OWN_TITLE_ROW
