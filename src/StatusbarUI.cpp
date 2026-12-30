// The Preferences dialog of the status bar: see StatusbarUI.h

#include "StatusbarUI.h"

#include "dim_dialog.h"
#include "ocpn_plugin.h"

StatusbarPrefsDialogBase::StatusbarPrefsDialogBase(wxWindow* parent)
    : wxDialog(parent, wxID_ANY, _("Status Bar Preferences"), wxDefaultPosition,
               wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
#ifdef OWN_TITLE_ROW
  // Everything but the OK button is in a page that can scroll
  m_titleRow = NULL;
  m_page = new android_dialog::ScrolledPage(this);
  wxWindow* in = m_page->Contents();
  const int gap = wxMax(2, android_dialog::LineHeight() / 6);
#else
  wxWindow* in = this;
  const int gap = FromDIP(5);
#endif
  const wxSizerFlags label =
      wxSizerFlags().Align(wxALIGN_CENTER_VERTICAL).Border(wxALL, gap);
  auto addLabel = [&](wxSizer* sizer, wxWindow* window, const wxString& text) {
    sizer->Add(new wxStaticText(window, wxID_ANY, text), label);
  };

  wxBoxSizer* contents = new wxBoxSizer(wxVERTICAL);

  // One line for the text and one for the background: colour, transparency
  wxFlexGridSizer* colours = new wxFlexGridSizer(4, 0, 0);
  colours->AddGrowableCol(3);
  auto addColour = [&](const wxString& name, ColourControl*& colour,
                       SliderControl*& transparency) {
    addLabel(colours, in, name);
#ifdef OWN_TITLE_ROW
    colour = new ColourControl(in, wxID_ANY, name);
    transparency = new SliderControl(in, wxID_ANY, 0, 0, 255);
#else
    colour = new ColourControl(in, wxID_ANY);
    colour->SetMinSize(FromDIP(wxSize(76, 24)));
    transparency = new SliderControl(in, wxID_ANY, 0, 0, 255);
    transparency->SetMinSize(FromDIP(wxSize(120, -1)));
#endif
    colours->Add(colour, label);
    addLabel(colours, in, _("Transparency"));
    // wxEXPAND and an alignment exclude each other: the column makes it wide
    colours->Add(transparency, 1, wxEXPAND | wxALL, gap);
    colour->Bind(wxEVT_COLOURPICKER_CHANGED,
                 [this](wxColourPickerEvent&) { OnChanged(); });
    transparency->Bind(wxEVT_SLIDER,
                       [this](wxCommandEvent&) { OnChanged(); });
  };
  addColour(_("Text Color"), m_colourPicker, m_sTransparency);
  addColour(_("Background"), m_colourPickerBG, m_sTransparencyBG);
  contents->Add(colours, 0, wxEXPAND);

#ifdef OWN_TITLE_ROW
  // The numbers with their buttons below each other on a phone that is held
  // upright, else beside each other to need less height
  const wxRect screen = android_dialog::UsableScreen();
  const bool wide = screen.width > screen.height &&
                    screen.width > 30 * android_dialog::LineHeight();
  wxFlexGridSizer* position = new wxFlexGridSizer(wide ? 4 : 2, 0, 0);
#else
  wxFlexGridSizer* position = new wxFlexGridSizer(4, 0, 0);
#endif
  auto addNumber = [&](const wxString& name, NumberControl*& number) {
    addLabel(position, in, name);
#ifdef OWN_TITLE_ROW
    number = new NumberControl(in, wxID_ANY, 0, -1000, 10000);
#else
    number = new NumberControl(in, wxID_ANY, wxEmptyString, wxDefaultPosition,
                               wxDefaultSize, wxSP_ARROW_KEYS, -1000, 10000, 0);
#endif
    position->Add(number, label);
    number->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { OnChanged(); });
  };
  addNumber(_("X Position"), m_sXPosition);
  addNumber(_("Y Position"), m_sYPosition);

  auto addButton = [&](wxSizer* sizer, const wxString& name,
                       std::function<void()> pressed) {
    wxButton* button = new wxButton(in, wxID_ANY, name);
    sizer->Add(button, label);
    button->Bind(wxEVT_BUTTON, [pressed](wxCommandEvent&) { pressed(); });
  };
  const wxString layouts[] = {_("Horizontal"), _("Vertical")};
  m_cLayout = new wxChoice(in, wxID_ANY, wxDefaultPosition, wxDefaultSize, 2,
                           layouts);
  m_cLayout->SetSelection(0);
  m_cLayout->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { OnChanged(); });
  contents->Add(position, 0, wxEXPAND);
#ifdef OWN_TITLE_ROW
  // One line: the button says already that it is for the font
  wxBoxSizer* look = new wxBoxSizer(wxHORIZONTAL);
  addLabel(look, in, _("Layout"));
  look->Add(m_cLayout, label);
  addButton(look, _("Set Font"), [this]() { OnFont(); });
  contents->Add(look, 0, wxEXPAND);
#else
  addLabel(position, in, _("Font"));
  addButton(position, _("Set Font"), [this]() { OnFont(); });
  addLabel(position, in, _("Layout"));
  position->Add(m_cLayout, label);
#endif

  wxBoxSizer* builtin = new wxBoxSizer(wxHORIZONTAL);
  addLabel(builtin, in, _("Display String"));
  const wxString strings[] = {_("Select"), _("Default"), _("OwnShip"),
                              _("Multiline")};
  m_cBuiltinString = new wxChoice(in, wxID_ANY, wxDefaultPosition,
                                  wxDefaultSize, 4, strings);
  m_cBuiltinString->SetSelection(0);
  m_cBuiltinString->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) {
    OnBuiltinString(event.GetSelection());
    m_cBuiltinString->SetSelection(0);
  });
  builtin->Add(m_cBuiltinString, label);
  addButton(builtin, _("Info"), [this]() { OnDisplayStringInfo(); });
  contents->Add(builtin, 0, wxEXPAND);

  m_tDisplayString =
      new wxTextCtrl(in, wxID_ANY, wxEmptyString, wxDefaultPosition,
                     wxDefaultSize, wxTE_MULTILINE);
  m_tDisplayString->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { OnChanged(); });
  contents->Add(m_tDisplayString, 1, wxEXPAND | wxALL, gap);

  wxStdDialogButtonSizer* ok = new wxStdDialogButtonSizer();
  ok->AddButton(new wxButton(this, wxID_OK));
  ok->Realize();
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
#ifdef OWN_TITLE_ROW
  // Also on the line of OK, to need less height
  wxButton* about = new wxButton(this, wxID_ABOUT, _("About Author"));
  about->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAboutAuthor(); });
  ok->Add(about);
  in->SetSizer(contents);
  outer->Add(m_page, 1, wxEXPAND);
  // SetUpDialog moves them to the line of the resize corner
  outer->Add(ok, 0, wxEXPAND);
#else
  m_tDisplayString->SetMinSize(
      wxSize(FromDIP(420), 4 * m_tDisplayString->GetCharHeight()));
  outer->Add(contents, 1, wxEXPAND);
  wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
  addButton(buttons, _("About Author"), [this]() { OnAboutAuthor(); });
  buttons->AddStretchSpacer();
  buttons->Add(ok, wxSizerFlags().Align(wxALIGN_CENTER_VERTICAL)
                       .Border(wxALL, gap));
  outer->Add(buttons, 0, wxEXPAND);
#endif
  SetSizer(outer);
}

void StatusbarPrefsDialogBase::SetUp() {
#ifdef OWN_TITLE_ROW
  using namespace android_dialog;
  m_titleRow = SetUpDialog(this, std::vector<ScrolledPage*>(1, m_page));
#else
  GetSizer()->SetSizeHints(this);
  Centre();
  SetSchemeColours();
#endif
}

void StatusbarPrefsDialogBase::SetSchemeColours() {
#ifdef OWN_TITLE_ROW
  if (!m_titleRow) return;
  m_titleRow->SetColours();
  android_dialog::StyleControls(this);
#else
  DimeWindow(this);
  DimDialog(this);
#endif
  Refresh();
}
