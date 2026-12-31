/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  Status Bar Plugin
 * Author:   Sean D'Epagnier
 *
 ***************************************************************************
 *   Copyright (C) 2016 by Sean D'Epagnier
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             *
 ***************************************************************************
 */

#if defined(__linux__) && !defined(__ANDROID__) && !defined(GL_GLEXT_PROTOTYPES)
#define GL_GLEXT_PROTOTYPES     // Linux declares glUseProgram only with this
#endif

#include <wx/wx.h>
#include <wx/graphics.h>
#include <wx/fontdlg.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>

#include "pidc.h"
#include "StatusbarUI.h"
#include "statusbar_pi.h"
#include "scheme_colors.h"
#include "plugin_window.h"
#include "dim_dialog.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#ifdef __OCPN__ANDROID__
#define MIN_FONT_SIZE 10
#else
#define MIN_FONT_SIZE 8
#endif
#define MAX_FONT_SIZE 100
#define DEFAULT_FONT_SIZE 18

// the class factories, used to create and destroy instances of the PlugIn

extern "C" DECL_EXP opencpn_plugin* create_pi(void *ppimgr)
{
    return new statusbar_pi(ppimgr);
}

extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p)
{
    delete p;
}

StatusbarPrefsDialog::StatusbarPrefsDialog( wxWindow *parent, statusbar_pi &plugin )
    : StatusbarPrefsDialogBase( parent ),
      m_statusbar_pi(&plugin), m_automaticY(false), m_shownY(0)
{
    // Every change is used at once, so OK and the X do the same
    Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Finish(); }, wxID_OK);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Finish(); }, wxID_CANCEL);
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) { Finish(); });
}

void StatusbarPrefsDialog::Finish()
{
    if(!m_statusbar_pi)
        return;
    SaveConfig();
    statusbar_pi *plugin = m_statusbar_pi;
    m_statusbar_pi = nullptr;
    HideWindow(this);
    Destroy();
    plugin->PreferencesClosed();
}

void StatusbarPrefsDialog::LoadConfig()
{
    if(!m_statusbar_pi)
        return;
    StatusbarConfig &c = m_statusbar_pi->m_config;

    m_colourPicker->SetColour(c.color);
    m_sTransparency->SetValue(255-c.color.Alpha());
    m_colourPickerBG->SetColour(c.bgcolor);
    m_sTransparencyBG->SetValue(255-c.bgcolor.Alpha());

    m_sXPosition->SetValue(c.XPosition);
    m_automaticY = c.YPosition == AUTOMATIC_POSITION;
    m_shownY = m_statusbar_pi->GetYPosition();
    m_sYPosition->SetValue(m_shownY);

    // ChangeValue: no event, or the half loaded dialog would be saved
    m_tDisplayString->ChangeValue(c.DisplayString);
    m_cLayout->SetSelection(c.vertical ? 1 : 0);
}

void StatusbarPrefsDialog::OnChanged()
{
    if(!m_statusbar_pi)
        return;
    SaveConfig();
    m_statusbar_pi->RefreshCanvases();
}

void StatusbarPrefsDialog::SaveConfig()
{
    if(!m_statusbar_pi)
        return;
    StatusbarConfig &c = m_statusbar_pi->m_config;

    c.color = m_colourPicker->GetColour();
    c.color.Set(c.color.Red(), c.color.Green(), c.color.Blue(), 255-m_sTransparency->GetValue());

    c.bgcolor = m_colourPickerBG->GetColour();
    c.bgcolor.Set(c.bgcolor.Red(), c.bgcolor.Green(), c.bgcolor.Blue(), 255-m_sTransparencyBG->GetValue());

    c.XPosition = m_sXPosition->GetValue();
    if(!m_automaticY || m_sYPosition->GetValue() != m_shownY) {
        c.YPosition = m_sYPosition->GetValue();
        m_automaticY = false;
    }

    if(c.font.GetPointSize() < MIN_FONT_SIZE)
        c.font.SetPointSize(MIN_FONT_SIZE);

    c.DisplayString = m_tDisplayString->GetValue();
    c.vertical = m_cLayout->GetSelection() == 1;
}

//-----------------------------------------------------------------------------
//
//    StatusBar PlugIn Implementation
//
//-----------------------------------------------------------------------------

statusbar_pi::statusbar_pi(void *ppimgr)
    :opencpn_plugin_118(ppimgr),
     m_bRendered(false),
     m_pressed(NO_ICON), m_moved(false), m_placing(false),
     m_pressCanvas(nullptr), m_released(0),
     m_cursor_lat(NAN), m_cursor_lon(NAN),
     m_ColorScheme(PI_GLOBAL_COLOR_SCHEME_RGB),
     m_unscaledFont(false)
{
    // nothing is known until the first fix arrives
    lastfix.Lat = lastfix.Lon = lastfix.Cog = lastfix.Sog = NAN;
    lastfix.Var = lastfix.Hdm = lastfix.Hdt = NAN;
    lastfix.FixTime = 0;
    lastfix.nSats = 0;

    m_TimeRefreshTimer.Bind(wxEVT_TIMER, &statusbar_pi::OnRefreshTimer, this);
    m_DateRefreshTimer.Bind(wxEVT_TIMER, &statusbar_pi::OnRefreshTimer, this);
    m_CursorRefreshTimer.Bind(wxEVT_TIMER, &statusbar_pi::OnRefreshTimer, this);
    m_PlaceTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
        m_placing = false;
        RefreshCanvases();
    });
}

statusbar_pi::~statusbar_pi()
{
    m_TimeRefreshTimer.Stop();
    m_DateRefreshTimer.Stop();
    m_CursorRefreshTimer.Stop();
}

int statusbar_pi::Init(void)
{
    AddLocaleCatalog( "opencpn-statusbar_pi" );

    // This is bugged, need to fix in core program so we know the scheme at start
    m_ColorScheme = PI_GLOBAL_COLOR_SCHEME_RGB;
    LoadConfig();

    CanvasTouch::Handler touch;
    touch.press = [this](wxWindow *canvas, const wxPoint &at) { return Press(canvas, at); };
    touch.move = [this](const wxPoint &at) { Move(at); };
    touch.release = [this]() { Release(); };
    m_touch.reset(new CanvasTouch(touch));

    return (WANTS_OVERLAY_CALLBACK    |
            WANTS_OPENGL_OVERLAY_CALLBACK    |
            WANTS_CURSOR_LATLON       |
            WANTS_CONFIG              |
//            WANTS_NMEA_SENTENCES |
            WANTS_NMEA_EVENTS |
            WANTS_MOUSE_EVENTS |
            WANTS_PREFERENCES
            );
}

bool statusbar_pi::DeInit(void)
{
    m_touch.reset();
    m_PlaceTimer.Stop();
    m_pressed = NO_ICON;
    m_placing = false;
    m_TimeRefreshTimer.Stop();
    m_DateRefreshTimer.Stop();
    m_CursorRefreshTimer.Stop();

    SaveConfig();

    // OpenCPN can unload the plugin right after this: nothing of it may be left,
    // not a window and not an event that waits
    DeletePendingEvents();
    if(StatusbarPrefsDialog *preferences = m_PreferencesDialog) {
        preferences->Abandon();
        m_PreferencesDialog = nullptr;
        DeleteNow(preferences);
    }
#ifdef OWN_TITLE_ROW
    android_dialog::ReleaseTouch();
#endif
    return true;
}

int statusbar_pi::GetAPIVersionMajor()
{
    return OCPN_API_VERSION_MAJOR;
}

int statusbar_pi::GetAPIVersionMinor()
{
    return OCPN_API_VERSION_MINOR;
}

int statusbar_pi::GetPlugInVersionMajor()
{
    return PLUGIN_VERSION_MAJOR;
}

int statusbar_pi::GetPlugInVersionMinor()
{
    return PLUGIN_VERSION_MINOR;
}

int statusbar_pi::GetPlugInVersionPatch()
{
    return PLUGIN_VERSION_PATCH;
}

int statusbar_pi::GetPlugInVersionPost()
{
    return PLUGIN_VERSION_TWEAK;
}


// The icon in OpenCPN's plugin list. OpenCPN shows it at about 40 pixels on a
// desktop and over 100 on a phone, so draw the SVG large enough to be scaled
// down only.
wxBitmap *statusbar_pi::GetPlugInBitmap()
{
    if(m_panelBitmap.IsOk())
        return &m_panelBitmap;

    const int size = 128;
    wxFileName fn;
    fn.SetPath(GetPluginDataDir("statusbar_pi"));
    fn.AppendDir("data");
    fn.SetFullName("statusbar_panel.svg");
    if(fn.FileExists()) {
#if wxCHECK_VERSION(3, 1, 6) && !defined(__OCPN__ANDROID__)
        wxBitmapBundle bundle =
            wxBitmapBundle::FromSVGFile(fn.GetFullPath(), wxSize(size, size));
        if(bundle.IsOk())
            m_panelBitmap = bundle.GetBitmap(wxSize(size, size));
#endif
        if(!m_panelBitmap.IsOk())
            m_panelBitmap = GetBitmapFromSVGFile(fn.GetFullPath(), size, size);
    }
    if(!m_panelBitmap.IsOk()) {
        fn.SetFullName("statusbar_panel.png");
        wxImage png;
        if(fn.FileExists() && png.LoadFile(fn.GetFullPath(), wxBITMAP_TYPE_PNG))
            m_panelBitmap = wxBitmap(png);
    }
    if(!m_panelBitmap.IsOk()) {
        wxLogWarning("Statusbar panel icon has NOT been loaded");
        m_panelBitmap = wxBitmap(32, 32);   // OpenCPN needs a bitmap
    }
    return &m_panelBitmap;
}

wxString statusbar_pi::GetCommonName()
{
     return PLUGIN_COMMON_NAME;
}

wxString statusbar_pi::GetShortDescription()
{
   return _(PLUGIN_SHORT_DESCRIPTION);

}

wxString statusbar_pi::GetLongDescription()
{
    return _(PLUGIN_LONG_DESCRIPTION);

}

static const wxString DefaultString = "Ship %02A %2.4B %D   %02E %2.4F %H   SOG %.2I  COG %03J    \
%02O %2.4P %R   %02S %2.4T %V   %03W  %.1X    Scale %Z";


void StatusbarPrefsDialog::OnFont()
{
    if(!m_statusbar_pi)
        return;
#ifdef OWN_TITLE_ROW
    android_dialog::FontDialog *dlg = new android_dialog::FontDialog(
        this, m_statusbar_pi->m_config.font, MIN_FONT_SIZE, MAX_FONT_SIZE);
    ShowAbove(dlg, [this, dlg](bool ok) {
        if(!ok || !m_statusbar_pi)
            return;
        m_statusbar_pi->m_config.font = dlg->GetSelectedFont();
        OnChanged();
    });
#else
    wxFontData init_font_data;
    init_font_data.SetInitialFont(m_statusbar_pi->m_config.font);
    wxFontDialog dlg(this, init_font_data);
    const int result = dlg.ShowModal();
    // The plugin can have been stopped in the meantime
    if(!m_statusbar_pi || result != wxID_OK || !dlg.GetFontData().GetChosenFont().IsOk())
        return;
    m_statusbar_pi->m_config.font = dlg.GetFontData().GetChosenFont();
    OnChanged();
#endif
}

void StatusbarPrefsDialog::OnBuiltinString( int selection )
{
    wxString OwnshipString = "Ship %02A %2.4B %D   %02E %2.4F %H   SOG %.2I  COG %03J";
    wxString MultilineString = "%02A %2.2B%D  %02E %2.2F%H  %.1I %03J\
\\n%02O %2.2P%R %02S %2.2T%V %03W %.2X %03.a";

    switch(selection) {
    case 0: break;
    case 1:  m_tDisplayString->SetValue(DefaultString); break;
    case 2:  m_tDisplayString->SetValue(OwnshipString); break;
    case 3:  m_tDisplayString->SetValue(MultilineString); break;
    }
}

#ifndef OWN_TITLE_ROW
static void ShowTextAbove(wxWindow *parent, const wxString &title, const wxString &text)
{
    wxDialog *dlg = new wxDialog(parent, wxID_ANY, title);
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(new wxStaticText(dlg, wxID_ANY, text), 1, wxEXPAND | wxALL, dlg->FromDIP(10));
    sizer->Add(dlg->CreateStdDialogButtonSizer(wxOK), 0, wxEXPAND | wxBOTTOM, dlg->FromDIP(10));
    dlg->SetSizerAndFit(sizer);
    dlg->CentreOnParent();
    DimeWindow(dlg);
    DimDialog(dlg);
    ShowAbove(dlg);
}
#endif

static void ShowDisplayStringInfo(wxWindow *parent)
{
    wxString text = _("\
Display String can include formats eg: \"%03.0E\" gives ship longitude \
the format specifier 03.0 gives how many places to round to, and to use leading 0's etc..\n\
The following are formats:\n\
%A ship lat degrees    %B ship lat minutes   %C ship lat seconds  %D ship N/S\n\
%E ship lon degrees    %F ship lon minutes   %G ship lon seconds  %H ship E/W\n\
%I ship sog            %J ship cog           %K ship heading true %L ship heading magnetic\n\
%O cursor lat degrees    %P cursor lat minutes   %Q cursor lat seconds   %R cursor N/S\n\
%S cursor lon degrees    %T cursor lon minutes   %U cursor lon seconds   %V cursor E/W\n\
%W from ship bearing to cursor\n\
%X distance to cursor mercator  %Y distance to cursor great circle  %Z chart scale\n\
%a viewport orientation angle\n\
%f frames rendered per second\n\
%d Date    %t Time    %z Time Zone\n\
%% print a percent");
    text += "\n" + wxString(_("With the vertical layout, a new line starts \
wherever there are two or more spaces."));
#ifdef OWN_TITLE_ROW
    android_dialog::ShowText(parent, _("Statusbar Information"), text);
#else
    ShowTextAbove(parent, _("Statusbar Information"), text);
#endif
}

void StatusbarPrefsDialog::OnSelectItems()
{
    // Each change is on the chart at once
    ShowAbove(new DisplayItemsDialog(
        this, m_tDisplayString->GetValue(),
        [this](const wxString &display) { m_tDisplayString->SetValue(display); },
        ShowDisplayStringInfo));
}

void StatusbarPrefsDialog::OnAboutAuthor()
{
    wxLaunchDefaultBrowser(ABOUT_AUTHOR_URL);
}

// One piece of the display string: plain text, or a %<width>.<decimals><code>
struct DisplayItem
{
    DisplayItem() : code(0), zero(false), width(0), decimals(0) {}

    wxString text;
    char code;              // 0 for plain text
    bool zero;              // pad with zeros
    int width, decimals;    // width of the part before the decimal point
};

static bool IsDigit(const wxString &s, size_t i)
{
    return i < s.length() && s[i] >= '0' && s[i] <= '9';
}

static int ReadNumber(const wxString &s, size_t &i, int max)
{
    int value = 0;
    for(; IsDigit(s, i); i++)
        value = wxMin(value * 10 + (int)(s[i].GetValue() - '0'), max);
    return value;
}

static std::vector<DisplayItem> ParseDisplayString(const wxString &s)
{
    std::vector<DisplayItem> items;
    DisplayItem plain;

    for(size_t i = 0; i < s.length(); i++) {
        if(s[i] == '\\') {
            if(++i >= s.length()) break;
            if(s[i] == '\\')
                plain.text += '\\';
            else if(s[i] == 'n')
                plain.text += '\n';
        } else if(s[i] == '%') {
            DisplayItem item;
            i++;
            item.zero = IsDigit(s, i) && s[i] == '0';
            item.width = ReadNumber(s, i, 20);
            if(i < s.length() && s[i] == '.') {
                i++;
                item.decimals = ReadNumber(s, i, 9);
            }
            // the user may still be typing this one
            if(i >= s.length()) break;

            wxUniChar::value_type code = s[i].GetValue();
            if(code >= 128) continue;
            item.code = (char)code;

            items.push_back(plain);
            plain.text.clear();
            items.push_back(item);
        } else
            plain.text += s[i];
    }
    items.push_back(plain);
    return items;
}

// Vertical layout: two or more spaces separate the groups of the text. Only
// those of the display string itself, not those that a value is padded with.
static const wxUniChar GroupEnd(1);

static wxString MarkGroups(const wxString &s)
{
    wxString marked;
    for(size_t i = 0; i < s.length();) {
        size_t end = i;
        while(end < s.length() && s[end] == ' ')
            end++;
        if(end - i >= 2) {
            marked += GroupEnd;
            i = end;
        } else
            marked += s[i++];
    }
    return marked;
}

// A new line for each mark, but no empty ones beside other line ends
static wxString SplitGroups(const wxString &s)
{
    wxString lines;
    for(size_t i = 0; i < s.length(); i++) {
        if(s[i] != GroupEnd)
            lines += s[i];
        else if(!lines.empty() && lines.Last() != '\n' &&
                i + 1 < s.length() && s[i + 1] != '\n' && s[i + 1] != GroupEnd)
            lines += '\n';
    }
    return lines;
}

// Format a value, rounded to the decimals asked for
static wxString FormatValue(const DisplayItem &item, double value, bool bearing = false)
{
    if(!std::isfinite(value))
        return "--";

    double scale = pow(10., item.decimals);
    value = floor(fabs(value) * scale + .5) / scale * (value < 0 ? -1 : 1);
    if(bearing && value >= 360)
        value -= 360;
    if(value == 0)
        value = 0;      // no "-0"

    int width = item.width;
    if(width && item.decimals)
        width += 1 + item.decimals;
    return wxString::Format(item.zero ? "%0*.*f" : "%*.*f", width, item.decimals, value);
}

// Splits a latitude or longitude in degrees, minutes and seconds. The whole
// position is rounded to the last digit that is displayed, so that the minutes
// and seconds never show 60.
class PositionParts
{
public:
    PositionParts(double value, const std::vector<DisplayItem> &items, char firstcode)
        : degrees(NAN), minutes(NAN), seconds(NAN)
    {
        if(!std::isfinite(value) || fabs(value) > 1000)
            return;

        int mindecimals = -1, secdecimals = -1;
        for(size_t i = 0; i < items.size(); i++) {
            if(items[i].code == firstcode + 1)
                mindecimals = wxMax(mindecimals, items[i].decimals);
            else if(items[i].code == firstcode + 2)
                secdecimals = wxMax(secdecimals, items[i].decimals);
        }

        value = fabs(value);
        if(secdecimals >= 0) {
            double s = Round(value * 3600, secdecimals);
            degrees = floor(s / 3600);
            s -= degrees * 3600;
            minutes = floor(s / 60);
            seconds = Clean(s - minutes * 60, secdecimals);
        } else if(mindecimals >= 0) {
            double m = Round(value * 60, mindecimals);
            degrees = floor(m / 60);
            minutes = Clean(m - degrees * 60, mindecimals);
        } else
            degrees = floor(value);
    }

    double degrees, minutes, seconds;

private:
    static double Round(double value, int decimals)
    {
        double scale = pow(10., decimals);
        return floor(value * scale + .5) / scale;
    }
    static double Clean(double value, int decimals) { return wxMax(Round(value, decimals), 0.); }
};

static wxString Hemisphere(double value, char positive, char negative)
{
    if(!std::isfinite(value))
        return "-";
    return wxString(value < 0 ? negative : positive);
}

wxString statusbar_pi::StatusString(PlugIn_ViewPort *vp)
{
    wxString outputtext;

    std::vector<DisplayItem> items = ParseDisplayString(m_config.DisplayString);

    PositionParts shiplat(lastfix.Lat, items, 'A'), shiplon(lastfix.Lon, items, 'E');
    PositionParts cursorlat(m_cursor_lat, items, 'O'), cursorlon(m_cursor_lon, items, 'S');

    // from the ship to the cursor
    bool known = std::isfinite(lastfix.Lat) && std::isfinite(lastfix.Lon) &&
        std::isfinite(m_cursor_lat) && std::isfinite(m_cursor_lon);
    double brg = NAN, dist = NAN;
    if(known)
        DistanceBearingMercator_Plugin(m_cursor_lat, m_cursor_lon,
                                       lastfix.Lat, lastfix.Lon, &brg, &dist);

    for(size_t i = 0; i < items.size(); i++) {
        const DisplayItem &item = items[i];
        const wxString degree = wxString::FromUTF8("\xC2\xB0");

        switch(item.code) {
        case 0:
            outputtext += m_config.vertical ? MarkGroups(item.text) : item.text;
            break;

        case 'A': outputtext += FormatValue(item, shiplat.degrees); break;
        case 'B': outputtext += FormatValue(item, shiplat.minutes); break;
        case 'C': outputtext += FormatValue(item, shiplat.seconds); break;
        case 'D': outputtext += Hemisphere(lastfix.Lat, 'N', 'S'); break;
        case 'E': outputtext += FormatValue(item, shiplon.degrees); break;
        case 'F': outputtext += FormatValue(item, shiplon.minutes); break;
        case 'G': outputtext += FormatValue(item, shiplon.seconds); break;
        case 'H': outputtext += Hemisphere(lastfix.Lon, 'E', 'W'); break;

        case 'I':
            outputtext += FormatValue(item, toUsrSpeed_Plugin(lastfix.Sog)) +
                " " + getUsrSpeedUnit_Plugin();
            break;
        case 'J': outputtext += FormatValue(item, lastfix.Cog, true) + degree; break;
        case 'K': outputtext += FormatValue(item, lastfix.Hdt, true) + degree; break;
        case 'L': outputtext += FormatValue(item, lastfix.Hdm, true) + degree; break;

        case 'O': outputtext += FormatValue(item, cursorlat.degrees); break;
        case 'P': outputtext += FormatValue(item, cursorlat.minutes); break;
        case 'Q': outputtext += FormatValue(item, cursorlat.seconds); break;
        case 'R': outputtext += Hemisphere(m_cursor_lat, 'N', 'S'); break;
        case 'S': outputtext += FormatValue(item, cursorlon.degrees); break;
        case 'T': outputtext += FormatValue(item, cursorlon.minutes); break;
        case 'U': outputtext += FormatValue(item, cursorlon.seconds); break;
        case 'V': outputtext += Hemisphere(m_cursor_lon, 'E', 'W'); break;

        case 'W': outputtext += FormatValue(item, brg, true) + degree; break;
        case 'X':
            outputtext += FormatValue(item, toUsrDistance_Plugin(dist)) +
                " " + getUsrDistanceUnit_Plugin();
            break;
        case 'Y': {
            double gcdist = NAN;
            if(known)
                gcdist = DistGreatCircle_Plugin(lastfix.Lat, lastfix.Lon,
                                                m_cursor_lat, m_cursor_lon);
            outputtext += FormatValue(item, toUsrDistance_Plugin(gcdist)) +
                " " + getUsrDistanceUnit_Plugin();
        } break;

        case 'Z':
            outputtext += wxString::Format(" %.0f (%3.1fx)",
                                           vp->chart_scale, 265*vp->view_scale_ppm );
            break;

        case 'a':
            outputtext += FormatValue(item, vp->rotation * 180 / M_PI);
            break;
        case 'f': {
            static wxLongLong last = 0;
            static double lpfps = 0;
            wxLongLong now = wxGetUTCTimeMillis();
            if(last != 0) {
                double ms = wxMax((now - last).ToDouble(), 1.);
                lpfps = .03 * 1000 / ms + .97 * lpfps;
                outputtext += FormatValue(item, lpfps);
            }
            last = now;
        } break;

        case 'd':
            outputtext += wxDateTime::Now().FormatDate();
            // force refresh at midnight
            if(!m_DateRefreshTimer.IsRunning())
                m_DateRefreshTimer.Start
                    (1000 * (24*60*60 + 1 - (wxDateTime::Now() -
                                             wxDateTime::Today()).GetSeconds().ToLong()),
                     wxTIMER_ONE_SHOT);
            break;
        case 't': {
            wxDateTime now = wxDateTime::Now();
            outputtext += now.Format("%H:%M");
            // force refresh when the next minute starts
            if(!m_TimeRefreshTimer.IsRunning())
                m_TimeRefreshTimer.Start(1000 * (61 - wxMin(now.GetSecond(), 59)),
                                         wxTIMER_ONE_SHOT);
        } break;
        case 'z':
            outputtext += wxDateTime::Now().Format("%Z");
            break;
        case '%': outputtext += "%"; break;
        }
    }

    return m_config.vertical ? SplitGroups(outputtext) : outputtext;
}

bool statusbar_pi::RenderOverlay(wxDC &dc, PlugIn_ViewPort *vp)
{
    piDC pidc(dc);
    Render(pidc, vp);
    return true;
}

#ifndef USE_ANDROID_GLES2
// OpenCPN or another plugin can leave a shader program active, and then nothing
// is drawn by the older functions of OpenGL that piDC uses. This turns it off,
// and on again afterwards.
class NoShaderProgram
{
public:
    NoShaderProgram() : m_use(nullptr), m_program(0)
    {
#ifdef __WXMSW__
        m_use = (UseProgram)wglGetProcAddress("glUseProgram");
#else
        m_use = glUseProgram;
#endif
        if(!m_use)
            return;
        glGetIntegerv(0x8B8D /* GL_CURRENT_PROGRAM */, &m_program);
        if(m_program)
            m_use(0);
    }
    ~NoShaderProgram()
    {
        if(m_use && m_program)
            m_use(m_program);
    }

private:
#ifdef __WXMSW__
    typedef void (WINAPI *UseProgram)(GLuint);
#else
    typedef void (*UseProgram)(GLuint);
#endif
    UseProgram m_use;
    GLint m_program;
};
#endif

bool statusbar_pi::RenderGLOverlay(wxGLContext *pcontext, PlugIn_ViewPort *vp)
{
#ifndef USE_ANDROID_GLES2
    NoShaderProgram noProgram;
    // The same for other settings that hide what is drawn here, such as a
    // texture that is still enabled
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT |
                 GL_LINE_BIT | GL_POLYGON_BIT | GL_PIXEL_MODE_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_ALPHA_TEST);
#endif
    piDC pidc;
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    pidc.SetVP(vp);
    Render(pidc, vp);
#ifndef USE_ANDROID_GLES2
    glPopAttrib();
#endif
    glDisable( GL_BLEND );
    return true;
}

// The size of all lines together, or draws them as well. wxWidgets for Android
// does not measure and draw more than one line in the same way.
static wxSize TextLines(wxDC &dc, const wxString &text, bool draw = false,
                        int x = 0, int y = 0)
{
    wxSize size(0, 0);
    wxStringTokenizer lines(text, "\n", wxTOKEN_RET_EMPTY_ALL);
    while(lines.HasMoreTokens()) {
        const wxString line = lines.GetNextToken();
        if(draw && !line.empty())
            dc.DrawText(line, x, y + size.y);
        // an empty line is as high as the others
        const wxSize extent = dc.GetTextExtent(line.empty() ? wxString("0") : line);
        if(!line.empty())
            size.x = wxMax(size.x, extent.x);
        size.y += extent.y;
    }
    return size;
}

// The height of a line of text in the dialogs, to make the icons large enough for
// a finger. 0 with a mouse.
static int TouchLine()
{
#ifdef OWN_TITLE_ROW
    return android_dialog::LineHeight();
#else
    wxWindow *canvas = GetOCPNCanvasWindow();
    return canvas && IsTouchInterface_PlugIn() ? canvas->GetCharHeight() : 0;
#endif
}

// How much larger than wxWidgets would draw this font it has to be, so that a
// point is 1/72 of an inch on the screen that OpenCPN is on.
static double TextScale(wxDC &dc, const wxFont &font, bool gl)
{
#if defined(__WXMSW__)
    // Windows: in a bitmap fonts have the size for 96 pixels per inch, whatever
    // the screen has. Look how large this one is really.
    wxUnusedVar(gl);
    wxWindow *canvas = GetOCPNCanvasWindow();
    dc.SetFont(font);
    const wxFontMetrics metrics = dc.GetFontMetrics();
    const int pixels = metrics.height - metrics.internalLeading;
    if(canvas && pixels > 0) {
        const double scale = font.GetPointSize() * canvas->GetDPI().y / 72. / pixels;
        if(fabs(scale - 1) > .1)    // less is only rounding
            return scale;
    }
#elif defined(__WXOSX__) || defined(__WXGTK3__)
    // OpenGL has the real pixels of the screen, a wxDC scales by itself
    wxUnusedVar(dc);
    wxUnusedVar(font);
    if(gl)
        return wxMax(1., OCPN_GetDisplayContentScaleFactor());
#else
    wxUnusedVar(dc);
    wxUnusedVar(font);
    wxUnusedVar(gl);
#endif
    return 1;
}

static double TextScale(wxDC *dc, const wxFont &font)
{
    if(dc)
        return TextScale(*dc, font, false);
    wxBitmap pixel(1, 1);
    wxMemoryDC mdc(pixel);
    return TextScale(mdc, font, true);
}

// Neither wxDC nor piDC apply the alpha of the text colour
const wxImage &statusbar_pi::TextImage(const wxString &text, const wxFont &font,
                                       const wxColour &color)
{
    if(m_textImage.IsOk() && text == m_imageText && font == m_imageFont &&
       color == m_imageColor && color.Alpha() == m_imageColor.Alpha())
        return m_textImage;

    wxSize size;
    {
        wxBitmap pixel(1, 1);
        wxMemoryDC mdc(pixel);
        mdc.SetFont(font);
        size = TextLines(mdc, text);
    }
    size.IncTo(wxSize(1, 1));

#ifdef __OCPN__ANDROID__
    wxBitmap bmp(size.x, size.y);
#else
    wxBitmap bmp(size.x, size.y, 24);
#endif
    {
        wxMemoryDC mdc(bmp);
        mdc.SetBackground(*wxBLACK_BRUSH);
        mdc.Clear();
        mdc.SetFont(font);
        mdc.SetTextForeground(*wxWHITE);
        mdc.SetBackgroundMode(wxTRANSPARENT);
        TextLines(mdc, text, true);
    }

    wxImage image = bmp.ConvertToImage();
    const int w = image.GetWidth(), h = image.GetHeight();
    unsigned char *rgb = image.GetData();
    unsigned char *alpha = (unsigned char *)malloc(w * h);
    for(int i = 0; i < w * h; i++) {
        alpha[i] = rgb[3*i + 1] * color.Alpha() / 255;
        rgb[3*i + 0] = color.Red();
        rgb[3*i + 1] = color.Green();
        rgb[3*i + 2] = color.Blue();
    }
    image.SetAlpha(alpha);      // image takes ownership

    m_textImage = image;
    m_imageText = text;
    m_imageFont = font;
    m_imageColor = color;
    return m_textImage;
}

#ifndef USE_ANDROID_GLES2
// The text on its background, both with their transparency, in one image
static wxImage OnBackground(const wxImage &text, const wxColour &back, const wxSize &size)
{
    // The background is wider than the text
    wxImage image(size.x, size.y);
    image.SetAlpha((unsigned char *)calloc(size.x, size.y));
    const int copy = wxMin(size.x, text.GetWidth());
    for(int y = 0; y < wxMin(size.y, text.GetHeight()); y++) {
        memcpy(image.GetData() + 3 * y * size.x,
               text.GetData() + 3 * y * text.GetWidth(), 3 * copy);
        memcpy(image.GetAlpha() + y * size.x,
               text.GetAlpha() + y * text.GetWidth(), copy);
    }
    const int n = image.GetWidth() * image.GetHeight();
    unsigned char *rgb = image.GetData(), *alpha = image.GetAlpha();
    const int under[3] = {back.Red(), back.Green(), back.Blue()};
    for(int i = 0; i < n; i++) {
        // in 1/255 of 1/255
        const int over = alpha[i] * 255, below = back.Alpha() * (255 - alpha[i]);
        const int all = over + below;
        if(!all)
            continue;
        for(int c = 0; c < 3; c++)
            rgb[3*i + c] = (rgb[3*i + c] * over + under[c] * below + all / 2) / all;
        alpha[i] = (all + 127) / 255;
    }
    return image;
}
#endif

#ifdef USE_ANDROID_GLES2
// piDC cannot draw a bitmap with OpenGL ES
static void DrawImageGLES(piDC &dc, const wxImage &image, int x, int y,
                          PlugIn_ViewPort *vp)
{
    const int w = image.GetWidth(), h = image.GetHeight();
    int tw = 1, th = 1;     // powers of 2, for old devices
    while(tw < w) tw *= 2;
    while(th < h) th *= 2;

    const unsigned char *rgb = image.GetData(), *alpha = image.GetAlpha();
    std::vector<unsigned char> data(4 * w * h);
    for(int i = 0; i < w * h; i++) {
        data[4*i + 0] = rgb[3*i + 0];
        data[4*i + 1] = rgb[3*i + 1];
        data[4*i + 2] = rgb[3*i + 2];
        data[4*i + 3] = alpha[i];
    }

    GLuint texture = 0;
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE,
                    data.data());

    const float u = (float)w / tw, v = (float)h / th;
    float uv[8] = {0, 0, u, 0, u, v, 0, v};
    float coords[8] = {0, 0, (float)w, 0, (float)w, (float)h, 0, (float)h};
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    dc.RenderSingleTexture(coords, uv, vp, x, y, 0);
    glDisable(GL_BLEND);
    glDeleteTextures(1, &texture);
}
#endif

void statusbar_pi::Render(piDC &dc, PlugIn_ViewPort *vp)
{
    m_LastRefresh.Start();
    m_bRendered = true;

    m_barSize = wxSize(0, 0);

    wxString outputtext = StatusString(vp);
    if(outputtext.empty())
        return;

    const StatusbarConfig &c = m_config;
    wxDC *wdc = dc.GetDC();     // nullptr with OpenGL
    double scale = TextScale(wdc, c.font);
    if(m_unscaledFont) {
        // The size was chosen when the text did not follow the screen: keep the
        // text as large as it was
        m_unscaledFont = false;
        m_config.font.SetPointSize(
            wxMax(MIN_FONT_SIZE, wxRound(c.font.GetPointSize() / scale)));
        scale = TextScale(wdc, c.font);
    }
    const wxFont font = scale == 1 ? c.font : c.font.Scaled(scale);

    // Not piDC::GetTextExtent, which returns 2000 pixels at most
    wxSize size;
    if(wdc) {
        wdc->SetFont(font);
        size = TextLines(*wdc, outputtext);
    } else
        size = TextImage(outputtext, font, c.color).GetSize();
    if(size.x <= 0 || size.y <= 0)
        return;

    // Room for the icons at the end of the first line
    wxSize line;
    {
        const wxString first = outputtext.BeforeFirst('\n');
        const wxString measured = first.empty() ? wxString("0") : first;
        if(wdc)
            line = wdc->GetTextExtent(measured);
        else {
            wxBitmap pixel(1, 1);
            wxMemoryDC mdc(pixel);
            mdc.SetFont(font);
            line = mdc.GetTextExtent(measured);
        }
        if(first.empty())
            line.x = 0;
    }
    m_iconSize = wxSize(wxMax(line.y, TouchLine() * 8 / 5), line.y);
    size.x = wxMax(size.x, line.x + line.y / 4 + 2 * m_iconSize.x);
    m_barSize = size;

    // the canvas being drawn, which is not always the main one
    const wxSize chart(vp->pix_width, vp->pix_height);
    const wxPoint position = BarPosition(chart);
    const int px = position.x, py = position.y;

    const wxPoint icons = IconArea(chart).GetPosition();
    // They are over the text if the end of the status bar is not on the chart
    const bool over = icons.x < px + size.x - 2 * m_iconSize.x || icons.y != py;
    const wxImage &iconImage =
        IconImage(c.color, over ? wxColour(c.bgcolor.Red(), c.bgcolor.Green(),
                                           c.bgcolor.Blue(), wxMax(c.bgcolor.Alpha(), 200))
                                : wxColour(0, 0, 0, 0));

    if(m_touch)
        for(int i = 0; i < GetCanvasCount(); i++)
            m_touch->Watch(GetCanvasByIndex(i));

    if(!wdc) {
#ifdef USE_ANDROID_GLES2
        if(c.bgcolor.Alpha()) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(c.bgcolor));
            dc.DrawRectangle(px, py, size.x, size.y);
        }
        if(c.color.Alpha())
            DrawImageGLES(dc, m_textImage, px, py, vp);
        DrawImageGLES(dc, iconImage, icons.x, icons.y, vp);
#else
        if(c.color.Alpha() || c.bgcolor.Alpha())
            dc.DrawBitmap(wxBitmap(OnBackground(m_textImage, c.bgcolor, size), 32),
                          px, py, true);
        dc.DrawBitmap(wxBitmap(iconImage, 32), icons.x, icons.y, true);
#endif
        return;
    }

#if wxUSE_GRAPHICS_CONTEXT
    if(c.bgcolor.Alpha()) {
        wxGraphicsContext *pgc = nullptr;
        if(wxMemoryDC *pmdc = wxDynamicCast(wdc, wxMemoryDC))
            pgc = wxGraphicsContext::Create( *pmdc );
        else if(wxClientDC *pcdc = wxDynamicCast(wdc, wxClientDC))
            pgc = wxGraphicsContext::Create( *pcdc );
        if(pgc) {
            pgc->SetBrush(wxBrush(c.bgcolor));
            pgc->DrawRectangle(px, py, size.x, size.y);
            delete pgc;
        }
    }
#endif

    if(c.color.Alpha() == 255) {
        wdc->SetTextForeground(c.color);
        wdc->SetBackgroundMode(wxTRANSPARENT);
        TextLines(*wdc, outputtext, true, px, py);
    } else if(c.color.Alpha())
        wdc->DrawBitmap(wxBitmap(TextImage(outputtext, font, c.color), 32),
                        px, py, true);
    wdc->DrawBitmap(wxBitmap(iconImage, 32), icons.x, icons.y, true);
}

wxPoint statusbar_pi::BarPosition(const wxSize &chart) const
{
    return wxPoint(m_config.XPosition,
                   chart.y - GetYPosition() - m_barSize.y);
}

wxRect statusbar_pi::IconArea(const wxSize &chart) const
{
    const wxPoint bar = BarPosition(chart);
    const wxSize size(2 * m_iconSize.x, m_iconSize.y);
    // Inside the chart, also if the status bar is not
    return wxRect(wxPoint(wxMax(0, wxMin(bar.x + m_barSize.x, chart.x) - size.x),
                          wxMax(0, wxMin(bar.y, chart.y - size.y))), size);
}

statusbar_pi::Icon statusbar_pi::IconAt(const wxPoint &at, const wxSize &chart) const
{
    if(m_barSize.x <= 0)
        return NO_ICON;
    const wxRect area = IconArea(chart);
    wxRect hit = area;
    const int finger = TouchLine() * 2;
    if(finger)
        hit.Inflate(finger / 6, wxMax(0, (finger - hit.height + 1) / 2));
    if(!hit.Contains(at))
        return NO_ICON;
    return at.x < area.x + area.width / 2 ? MENU_ICON : DOT_ICON;
}

const wxImage &statusbar_pi::IconImage(const wxColour &color, const wxColour &back)
{
    // Also visible when the text is not
    const int opaque = wxMax((int)color.Alpha(), 128);
    const wxString key = wxString::Format("%d %d %d %u %u", m_iconSize.x, m_iconSize.y,
        (int)m_placing, (unsigned)color.GetRGBA(), (unsigned)back.GetRGBA());
    if(m_iconImage.IsOk() && key == m_iconKey)
        return m_iconImage;
    m_iconKey = key;

    const int w = 2 * m_iconSize.x, h = m_iconSize.y;
    const double unit = wxMin(m_iconSize.x, m_iconSize.y);
    auto inside = [&](double x, double y) {
        y -= h / 2.;
        if(x < m_iconSize.x) {
            // three lines
            x -= m_iconSize.x / 2.;
            const double row = fabs(y) < unit * .12 ? fabs(y) : fabs(fabs(y) - unit * .24);
            return fabs(x) < unit * .32 && row < unit * .05;
        }
        x -= m_iconSize.x * 1.5;
        const double radius = sqrt(x * x + y * y);
        // a larger ring while it waits for the place
        return m_placing ? radius < unit * .46 && radius > unit * .3 : radius < unit * .27;
    };

    wxImage image(w, h);
    unsigned char *alpha = (unsigned char *)malloc(w * h);
    for(int i = 0; i < w * h; i++) {
        int covered = 0;        // of 16 points in this pixel: smooth edges
        for(int k = 0; k < 16; k++)
            covered += inside(i % w + (k % 4 + .5) / 4, i / w + (k / 4 + .5) / 4);
        const int over = covered * opaque * 255 / 16;
        const int below = back.Alpha() * (255 * 255 - over) / 255;
        const int all = over + below;
        image.SetRGB(i % w, i / w,
                     all ? (color.Red() * (double)over + back.Red() * (double)below) / all : 0,
                     all ? (color.Green() * (double)over + back.Green() * (double)below) / all : 0,
                     all ? (color.Blue() * (double)over + back.Blue() * (double)below) / all : 0);
        alpha[i] = (all + 127) / 255;
    }
    image.SetAlpha(alpha);      // image takes ownership
    m_iconImage = image;
    return m_iconImage;
}

// Mouse positions are not in the pixels of the chart on these systems, if the
// screen is scaled
static double ChartScale(wxWindow *canvas)
{
#if defined(__WXOSX__) || defined(__WXGTK3__)
    return canvas->GetContentScaleFactor();
#else
    wxUnusedVar(canvas);
    return 1;
#endif
}

static wxPoint ChartPoint(wxWindow *canvas, const wxPoint &at)
{
    const double scale = ChartScale(canvas);
    return wxPoint(wxRound(at.x * scale), wxRound(at.y * scale));
}

static wxSize ChartSize(wxWindow *canvas)
{
    const wxPoint size = ChartPoint(canvas, wxPoint(canvas->GetClientSize().x,
                                                    canvas->GetClientSize().y));
    return wxSize(size.x, size.y);
}

bool statusbar_pi::Press(wxWindow *canvas, const wxPoint &at)
{
    if(m_PreferencesDialog)
        return false;
    const wxPoint point = ChartPoint(canvas, at);
    const wxSize chart = ChartSize(canvas);
    const Icon icon = IconAt(point, chart);
    if(icon == NO_ICON && !m_placing)
        return false;
    m_pressed = NO_ICON;
    // One touch can arrive twice, as a touch and as a mouse click
    if(wxGetLocalTimeMillis() - m_released < (TouchLine() ? 300 : 0))
        return true;

    m_pressCanvas = canvas;
    m_pressed = icon;
    m_pressAt = point;
    // From where its icons are, also when the rest is not on the chart: then the
    // dot stays under the mouse or finger
    const wxRect area = IconArea(chart);
    m_barAt = wxPoint(area.x + area.width, area.y);
    m_moved = false;
    if(m_placing && icon == NO_ICON) {
        // Put the dot here, and let it follow
        const wxPoint dot(area.x + 3 * area.width / 4, area.y + area.height / 2);
        m_pressed = DOT_ICON;
        m_moved = true;
        m_barAt += point - dot;
        MoveBar(m_barAt);
    }
    return true;
}

void statusbar_pi::Move(const wxPoint &at)
{
    if(m_pressed == NO_ICON)
        return;
    const wxPoint by = ChartPoint(m_pressCanvas, at) - m_pressAt;
    // A click or a tap is not always quite steady
    const int slop = wxMax(3, TouchLine() / 2);
    if(abs(by.x) > slop || abs(by.y) > slop)
        m_moved = true;
    if(m_moved && m_pressed == DOT_ICON)
        MoveBar(m_barAt + by);
}

void statusbar_pi::Release()
{
    const Icon icon = m_pressed;
    m_pressed = NO_ICON;
    m_released = wxGetLocalTimeMillis();
    if(icon == MENU_ICON && !m_moved) {
        // Later, not inside the event of the chart: the dialog has its own
        CallAfter([this]() { ShowPreferencesDialog(GetOCPNCanvasWindow()); });
    } else if(icon == DOT_ICON) {
        const bool wasPlacing = m_placing;
        m_placing = false;
        m_PlaceTimer.Stop();
        if(m_moved)
            SaveConfig();
        else if(!wasPlacing && TouchLine()) {
            // A tap: the next one shows where to put the status bar
            m_placing = true;
            m_PlaceTimer.StartOnce(10000);
        }
        RefreshCanvases();
    }
}

void statusbar_pi::MoveBar(const wxPoint &topright)
{
    // The width changes with the text, also during the drag
    wxPoint topleft(topright.x - m_barSize.x, topright.y);
    const wxSize chart = ChartSize(m_pressCanvas);
    // The end with the icons stays on the chart, and all of it if it fits. Not
    // less than the preferences allow.
    const int left = wxMax(-1000, wxMin(0, chart.x - m_barSize.x));
    topleft.x = wxMax(left, wxMin(topleft.x, wxMax(0, chart.x - m_barSize.x)));
    topleft.y = wxMax(0, wxMin(topleft.y, wxMax(0, chart.y - m_barSize.y)));
    m_config.XPosition = topleft.x;
    m_config.YPosition = chart.y - topleft.y - m_barSize.y;
    // On top of the chart bar: follow its height again
    if(abs(m_config.YPosition - GetChartbarHeight()) <= m_iconSize.y / 4)
        m_config.YPosition = AUTOMATIC_POSITION;
    RefreshCanvases();
}

bool statusbar_pi::MouseEventHook(wxMouseEvent &event)
{
    wxWindow *canvas = wxDynamicCast(event.GetEventObject(), wxWindow);
    if(!canvas)
        return false;
    const wxPoint at = event.GetPosition();
    if(event.LeftDown() || event.LeftDClick())
        return Press(canvas, at);
    if(m_pressed != NO_ICON) {
        if(event.Leaving())
            return true;        // still held: the drag goes on
        if(event.LeftUp() || !event.LeftIsDown())
            Release();          // or it was released outside of the chart
        else
            Move(at);
        return true;
    }
    if(event.LeftUp() && wxGetLocalTimeMillis() - m_released < 300 &&
       IconAt(ChartPoint(canvas, at), ChartSize(canvas)) != NO_ICON)
        return true;            // the second one of the same touch
#ifndef __OCPN__ANDROID__
    // OpenCPN sets its own cursor again with the next movement
    if(event.Moving()) {
        const Icon icon = IconAt(ChartPoint(canvas, at), ChartSize(canvas));
        if(icon != NO_ICON)
            canvas->SetCursor(wxCursor(icon == DOT_ICON ? wxCURSOR_SIZING : wxCURSOR_HAND));
    }
#endif
    return false;
}

void statusbar_pi::RefreshCanvases()
{
    for(int i = 0; i < GetCanvasCount(); i++)
        RequestRefresh(GetCanvasByIndex(i));
}

void statusbar_pi::SetCursorLatLon(double lat, double lon)
{
    m_cursor_lat = lat, m_cursor_lon = lon;

    /* refresh but not too fast as it consumes much cpu */
    const long interval = 400;
    long elapsed = m_LastRefresh.Time();
    if(!m_bRendered || elapsed >= interval)
        RefreshCanvases();
    else if(!m_CursorRefreshTimer.IsRunning())
        // show the last position, also if the cursor stops moving now
        m_CursorRefreshTimer.Start(interval - elapsed, wxTIMER_ONE_SHOT);
}

void statusbar_pi::SetPositionFixEx(PlugIn_Position_Fix_Ex &pfix)
{
    lastfix = pfix;
}

void statusbar_pi::ShowPreferencesDialog( wxWindow* parent )
{
    if(!parent)
        parent = GetOCPNCanvasWindow();
    if(!parent)
        return;
    parent = wxGetTopLevelParent(parent);

    if(m_PreferencesDialog) {   // already open
        if(m_PreferencesDialog->GetParent() == parent) {
            m_PreferencesDialog->Raise();
            return;
        }
        // It would be behind this window: open it again, in front
        m_PreferencesDialog->Close();
    }

    m_PreferencesDialog = new StatusbarPrefsDialog(parent, *this);
    m_PreferencesDialog->LoadConfig();
    m_PreferencesDialog->SetUp();
    m_PreferencesDialog->Show();
    m_PreferencesDialog->Raise();
}

void statusbar_pi::PreferencesClosed()
{
    m_PreferencesDialog = nullptr;
    SaveConfig();
    RefreshCanvases();
}

void statusbar_pi::SetColorScheme(PI_ColorScheme cs)
{
    SaveConfig();
    m_ColorScheme = cs;
    LoadConfig();

    if(m_PreferencesDialog) {
        // show the colors of the new scheme, or the old ones would be saved in it
        m_PreferencesDialog->LoadConfig();
        m_PreferencesDialog->SetSchemeColours();
    }
}

wxString statusbar_pi::ColorSchemeName()
{
    switch(m_ColorScheme) {
    case PI_GLOBAL_COLOR_SCHEME_RGB:   return "RGB";
    case PI_GLOBAL_COLOR_SCHEME_DAY:   return "DAY";
    case PI_GLOBAL_COLOR_SCHEME_DUSK:  return "DUSK";
    case PI_GLOBAL_COLOR_SCHEME_NIGHT: return "NIGHT";
    default: return "UNKNOWN";
    }
}

int statusbar_pi::GetYPosition() const
{
    // Asked for each time: its height depends on the screen and the settings
    if(m_config.YPosition == AUTOMATIC_POSITION)
        return GetChartbarHeight();

    return m_config.YPosition;
}

static wxString ColorFormat(const wxColour &c)
{
    return wxString::Format("rgba(%d, %d, %d, %s)",
                            c.Red(), c.Green(), c.Blue(),
                            wxString::FromCDouble(c.Alpha() / 255., 3));
}

static const char DefaultColor[] = "rgba(50, 0, 103, 1.000)";
static const char DefaultBackground[] = "rgba(56, 228, 28, 1.000)";

static wxColour ReadColor(wxFileConfig *pConf, const wxString &key,
                          const wxString &otherwise)
{
    wxColour color(pConf->Read(key, otherwise));
    return color.IsOk() ? color : wxColour(otherwise);
}

// Has the user chosen this colour for dusk or night? Up to version 1.1.18 the
// bright default colours for the day were stored for them as well.
static bool IsChosen(wxFileConfig *pConf, const wxString &key,
                     const wxString &bright)
{
    wxString color;
    return pConf->Read(key, &color) && color != bright && wxColour(color).IsOk();
}

bool statusbar_pi::LoadConfig(void)
{
    wxFileConfig *pConf = GetOCPNConfigObject();

    if(!pConf)
        return false;

    StatusbarConfig &c = m_config;

    pConf->SetPath( "/PlugIns/StatusBar" );

    const wxString scheme = ColorSchemeName();
    if(IsDarkScheme(m_ColorScheme)) {
        // Until the user chooses others, the colours for the day, but darker
        if(IsChosen(pConf, "ColorBG" + scheme, DefaultBackground))
            c.bgcolor = ReadColor(pConf, "ColorBG" + scheme, DefaultBackground);
        else
            c.bgcolor = DimmedBackground(
                ReadColor(pConf, "ColorBGDAY", DefaultBackground), m_ColorScheme);
        if(IsChosen(pConf, "Color" + scheme, DefaultColor))
            c.color = ReadColor(pConf, "Color" + scheme, DefaultColor);
        else
            c.color = DimmedText(ReadColor(pConf, "ColorDAY", DefaultColor),
                                 c.bgcolor, m_ColorScheme);
    } else {
        c.color = ReadColor(pConf, "Color" + scheme, DefaultColor);
        c.bgcolor = ReadColor(pConf, "ColorBG" + scheme, DefaultBackground);
    }
    m_loadedColor = c.color;
    m_loadedBackground = c.bgcolor;

    pConf->Read( "XPosition", &c.XPosition, 0 );
    pConf->Read( "YPosition", &c.YPosition, AUTOMATIC_POSITION );

    int fontsize, fontweight, fontstyle;
    wxString fontfacename;
    pConf->Read( "FontSize", &fontsize, DEFAULT_FONT_SIZE );
    // Up to version 1.1.18 the text had the same number of pixels on all screens
    bool scaled;
    pConf->Read( "FontScaled", &scaled, false );
    m_unscaledFont = !scaled && fontsize != DEFAULT_FONT_SIZE;
    pConf->Read( "FontWeight", &fontweight, wxFONTWEIGHT_NORMAL);
    pConf->Read( "FontStyle", &fontstyle, wxFONTSTYLE_NORMAL);
    pConf->Read( "FontFaceName", &fontfacename, wxEmptyString );
    if(fontsize < MIN_FONT_SIZE)
        fontsize = MIN_FONT_SIZE;
    if(fontstyle != wxFONTSTYLE_ITALIC && fontstyle != wxFONTSTYLE_SLANT)
        fontstyle = wxFONTSTYLE_NORMAL;
#ifdef OWN_TITLE_ROW
    // Without a name Android can take a font that is too thin to read
    if(fontfacename.empty())
        fontfacename = android_dialog::FontFace();
#endif

    c.font = wxFont(fontsize, wxFONTFAMILY_DEFAULT, (wxFontStyle)fontstyle, (wxFontWeight)fontweight, false, fontfacename);

    pConf->Read( "DisplayString", &c.DisplayString, DefaultString );
    pConf->Read( "Vertical", &c.vertical, false );

    return true;
}

bool statusbar_pi::SaveConfig(void)
{
    wxFileConfig *pConf = GetOCPNConfigObject();

    if(!pConf)
        return false;

    StatusbarConfig &c = m_config;

    pConf->SetPath( "/PlugIns/StatusBar" );

    // Colours for dusk and night only when the user has changed them, so that
    // the others go on following those for the day
    const wxString scheme = ColorSchemeName();
    if(!IsDarkScheme(m_ColorScheme) || c.color.GetRGBA() != m_loadedColor.GetRGBA())
        pConf->Write( "Color" + scheme, ColorFormat(c.color) );
    if(!IsDarkScheme(m_ColorScheme) || c.bgcolor.GetRGBA() != m_loadedBackground.GetRGBA())
        pConf->Write( "ColorBG" + scheme, ColorFormat(c.bgcolor) );
    m_loadedColor = c.color;
    m_loadedBackground = c.bgcolor;

    pConf->Write( "XPosition", c.XPosition );
    pConf->Write( "YPosition", c.YPosition );

    pConf->Write( "FontSize", c.font.GetPointSize() );
    pConf->Write( "FontScaled", !m_unscaledFont );
    pConf->Write( "FontWeight", (int)c.font.GetWeight() );
    pConf->Write( "FontStyle", (int)c.font.GetStyle() );
    pConf->Write( "FontFaceName", c.font.GetFaceName() );

    pConf->Write( "DisplayString", c.DisplayString );
    pConf->Write( "Vertical", c.vertical );

	return true;
}

void statusbar_pi::OnRefreshTimer( wxTimerEvent & )
{
    RefreshCanvases();
}
