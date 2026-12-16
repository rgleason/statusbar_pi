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

#include "wx/wx.h"
#include <wx/graphics.h>
#include <wx/fontdlg.h>

#include "pidc.h"
#include "StatusbarUI.h"
#include "TexFont.h"
#include "statusbar_pi.h"
#include "icons.h"

#include <cmath>
#include <limits>
#include <vector>

#ifdef USE_ANDROID_GLES2
#include "qdebug.h"
#endif

#ifdef __OCPN__ANDROID__
#define MIN_FONT_SIZE 10
#else
#define MIN_FONT_SIZE 8
#endif

// the class factories, used to create and destroy instances of the PlugIn

extern "C" DECL_EXP opencpn_plugin* create_pi(void *ppimgr)
{
    return new statusbar_pi(ppimgr);
}

extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p)
{
    delete p;
}

void StatusbarPrefsDialog::LoadConfig()
{
    StatusbarConfig &c = m_statusbar_pi.m_config;

    m_colourPicker->SetColour(c.color);
    m_sTransparency->SetValue(255-c.color.Alpha());
    m_colourPickerBG->SetColour(c.bgcolor);
    m_sTransparencyBG->SetValue(255-c.bgcolor.Alpha());

    m_sXPosition->SetValue(c.XPosition);
    m_sYPosition->SetValue(c.YPosition);

    // ChangeValue: no event, or the half loaded dialog would be saved
    m_tDisplayString->ChangeValue(c.DisplayString);
}

void StatusbarPrefsDialog::Refresh()
{
    SaveConfig();
    m_statusbar_pi.RefreshCanvases();
}

void StatusbarPrefsDialog::SaveConfig()
{
    StatusbarConfig &c = m_statusbar_pi.m_config;

    c.color = m_colourPicker->GetColour();
    c.color.Set(c.color.Red(), c.color.Green(), c.color.Blue(), 255-m_sTransparency->GetValue());

    c.bgcolor = m_colourPickerBG->GetColour();
    c.bgcolor.Set(c.bgcolor.Red(), c.bgcolor.Green(), c.bgcolor.Blue(), 255-m_sTransparencyBG->GetValue());

    c.XPosition = m_sXPosition->GetValue();
    c.YPosition = m_sYPosition->GetValue();

#ifdef __OCPN__ANDROID__
//    if(m_fontPicker->m_bUsed)
#endif
//        c.font = m_fontPicker->GetSelectedFont();
    if(c.font.GetPointSize() < MIN_FONT_SIZE)
        c.font.SetPointSize(MIN_FONT_SIZE);

    c.DisplayString = m_tDisplayString->GetValue();
}

//-----------------------------------------------------------------------------
//
//    StatusBar PlugIn Implementation
//
//-----------------------------------------------------------------------------

statusbar_pi::statusbar_pi(void *ppimgr)
    :opencpn_plugin_118(ppimgr),
     m_bRendered(false),
     m_PreferencesDialog(NULL),
     m_cursor_lat(NAN), m_cursor_lon(NAN),
     m_ColorScheme(PI_GLOBAL_COLOR_SCHEME_RGB)
{
    // nothing is known until the first fix arrives
    lastfix.Lat = lastfix.Lon = lastfix.Cog = lastfix.Sog = NAN;
    lastfix.Var = lastfix.Hdm = lastfix.Hdt = NAN;
    lastfix.FixTime = 0;
    lastfix.nSats = 0;

    m_TimeRefreshTimer.Connect(wxEVT_TIMER, wxTimerEventHandler
                               ( statusbar_pi::OnRefreshTimer ), NULL, this);
    m_DateRefreshTimer.Connect(wxEVT_TIMER, wxTimerEventHandler
                               ( statusbar_pi::OnRefreshTimer ), NULL, this);
    m_CursorRefreshTimer.Connect(wxEVT_TIMER, wxTimerEventHandler
                                 ( statusbar_pi::OnRefreshTimer ), NULL, this);

    // Create the PlugIn icons
    initialize_images();

	// Create the PlugIn icons  -from shipdriver
    // loads png file for the listing panel icon
    wxFileName fn;
    auto path = GetPluginDataDir("statusbar_pi");
    fn.SetPath(path);
    fn.AppendDir("data");
    fn.SetFullName("statusbar_panel.png");

    path = fn.GetFullPath();

    wxInitAllImageHandlers();

    wxLogDebug(wxString("Using icon path: ") + path);
    if (!wxImage::CanRead(path)) {
        wxLogDebug("Initiating image handlers.");
        wxInitAllImageHandlers();
    }
    wxImage panelIcon(path);
    if (panelIcon.IsOk())
        m_panelBitmap = wxBitmap(panelIcon);
    else
        wxLogWarning("Statusbar panel icon has NOT been loaded");
// End of from Shipdriver

}

statusbar_pi::~statusbar_pi()
{
    m_TimeRefreshTimer.Stop();
    m_DateRefreshTimer.Stop();
    m_CursorRefreshTimer.Stop();
}

int statusbar_pi::Init(void)
{
    AddLocaleCatalog( _T("opencpn-statusbar_pi") );

    // This is bugged, need to fix in core program so we know the scheme at start
    m_ColorScheme = PI_GLOBAL_COLOR_SCHEME_RGB;
    LoadConfig();

    return (WANTS_OVERLAY_CALLBACK    |
            WANTS_OPENGL_OVERLAY_CALLBACK    |
            WANTS_CURSOR_LATLON       |
            WANTS_CONFIG              |
//            WANTS_NMEA_SENTENCES |
            WANTS_NMEA_EVENTS |
            WANTS_PREFERENCES
            );
}

bool statusbar_pi::DeInit(void)
{
    m_TimeRefreshTimer.Stop();
    m_DateRefreshTimer.Stop();
    m_CursorRefreshTimer.Stop();

    SaveConfig();
    if(m_PreferencesDialog && m_PreferencesDialog->IsModal())
        m_PreferencesDialog->EndModal(wxID_CANCEL);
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


// Converts  icon.cpp file to an image. Original process
//wxBitmap *statusbar_pi::GetPlugInBitmap()
//{
//    return _img_statusbar;
//}

// Shipdriver uses the climatology_panel.png file to make the bitmap.
wxBitmap *statusbar_pi::GetPlugInBitmap()  { return &m_panelBitmap; }
// End of shipdriver process


wxString statusbar_pi::GetCommonName()
{
     return _T(PLUGIN_COMMON_NAME);
}

wxString statusbar_pi::GetShortDescription()
{
   return _(PLUGIN_SHORT_DESCRIPTION);

}

wxString statusbar_pi::GetLongDescription()
{
    return _(PLUGIN_LONG_DESCRIPTION);

}

wxString DefaultString = _T("Ship %02A %2.4B %D   %02E %2.4F %H   SOG %.2I  COG %03J    \
%02O %2.4P %R   %02S %2.4T %V   %03W  %.1X    Scale %Z");


void StatusbarPrefsDialog::OnFont( wxCommandEvent& event )
{
    StatusbarConfig &c = m_statusbar_pi.m_config;
    wxFontData init_font_data;
    init_font_data.SetInitialFont(c.font);
    wxFontDialog dlg(this, init_font_data);
    dlg.Centre();
    if (dlg.ShowModal() != wxID_CANCEL) {
        wxFontData font_data = dlg.GetFontData();
        c.font = font_data.GetChosenFont();
        Refresh();
    }
}

void StatusbarPrefsDialog::OnBuiltinString( wxCommandEvent& event )
{
    wxString OwnshipString = _T("Ship %02A %2.4B %D   %02E %2.4F %H   SOG %.2I  COG %03J");
    wxString MultilineString = _T("%02A %2.2B%D  %02E %2.2F%H  %.1I %03J\
\\n%02O %2.2P%R %02S %2.2T%V %03W %.2X %03.a");

    switch(event.GetSelection()) {
    case 0: break;
    case 1:  m_tDisplayString->SetValue(DefaultString); break;
    case 2:  m_tDisplayString->SetValue(OwnshipString); break;
    case 3:  m_tDisplayString->SetValue(MultilineString); break;
    }

    m_cBuiltinString->SetSelection(0);
}

void StatusbarPrefsDialog::OnDisplayStringInfo( wxCommandEvent& event )
{
    wxMessageDialog dlg( this, _("\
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
%% print a percent"), _("Statusbar Information"), wxOK | wxICON_INFORMATION );
    dlg.ShowModal();
}

void StatusbarPrefsDialog::OnAboutAuthor( wxCommandEvent& event )
{
    wxLaunchDefaultBrowser(_T(ABOUT_AUTHOR_URL));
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
        case 0: outputtext += item.text; break;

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

    return outputtext;
}

bool statusbar_pi::RenderOverlay(wxDC &dc, PlugIn_ViewPort *vp)
{
    piDC pidc(dc);
    Render(pidc, vp);
    return true;
}

bool statusbar_pi::RenderGLOverlay(wxGLContext *pcontext, PlugIn_ViewPort *vp)
{
    piDC pidc;
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    pidc.SetVP(vp);
    Render(pidc, vp);
    glDisable( GL_BLEND );
    return true;
}

#ifndef USE_ANDROID_GLES2
// Size of a text as it is drawn in a bitmap. On a high DPI display piDC measures
// it with another scale than it draws it.
static wxSize TextSize(const wxString &text, const wxFont &font)
{
    wxBitmap bmp(1, 1, 24);
    wxMemoryDC mdc(bmp);
    mdc.SetFont(font);
    return mdc.GetMultiLineTextExtent(text);
}

// Text with an alpha channel: neither wxDC nor piDC apply the alpha of the colour
static wxBitmap TransparentText(const wxString &text, const wxFont &font,
                                const wxColour &color, int width, int height)
{
    wxBitmap bmp(width, height, 24);
    {
        wxMemoryDC mdc(bmp);
        mdc.SetBackground(*wxBLACK_BRUSH);
        mdc.Clear();
        mdc.SetFont(font);
        mdc.SetTextForeground(*wxWHITE);
        mdc.DrawText(text, 0, 0);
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
    return wxBitmap(image, 32);
}
#endif

void statusbar_pi::Render(piDC &dc, PlugIn_ViewPort *vp)
{
    m_LastRefresh.Start();
    m_bRendered = true;

    wxString outputtext = StatusString(vp);
    if(outputtext.empty())
        return;

    StatusbarConfig &c = m_config;

    // the canvas being drawn, which is not always the main one
    int px = c.XPosition;
    int py = vp->pix_height - GetYPosition();

    int width, height;
    dc.SetFont(c.font);
    dc.GetTextExtent(outputtext, &width, &height);
#ifndef USE_ANDROID_GLES2
    if(!dc.GetDC()) {
        wxSize size = TextSize(outputtext, c.font);
        width = size.x, height = size.y;
    }
#endif
    py -= height;

    wxColour color = c.bgcolor;
    int alpha = c.bgcolor.Alpha();

#if wxUSE_GRAPHICS_CONTEXT
    if(alpha && dc.GetDC()) {
        wxGraphicsContext *pgc = NULL;
        wxMemoryDC *pmdc = wxDynamicCast(dc.GetDC(), wxMemoryDC);
        if( pmdc ) pgc = wxGraphicsContext::Create( *pmdc );
        else {
            wxClientDC *pcdc = wxDynamicCast(dc.GetDC(), wxClientDC);
            if( pcdc ) pgc = wxGraphicsContext::Create( *pcdc );
        }
        if(pgc) {
            pgc->SetBrush(wxColour(color.Red(), color.Green(), color.Blue(), alpha));
            pgc->DrawRectangle(px, py, width, height);
            delete pgc;
        }
    }
#endif

#ifndef USE_ANDROID_GLES2
    if(!dc.GetDC() || c.color.Alpha() < 255) {
        if(alpha && !dc.GetDC()) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(color));
            dc.DrawRectangle(px, py, width, height);
        }
        if(c.color.Alpha() && width > 0 && height > 0)
            dc.DrawBitmap(TransparentText(outputtext, c.font, c.color, width, height),
                          px, py, true);
        return;
    }
#endif

    if(!dc.GetDC())
        dc.SetTextBackground(color);
    dc.SetTextForeground(c.color);
    dc.DrawText(outputtext, px, py);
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
    if(m_PreferencesDialog)     // already open
        return;

    StatusbarPrefsDialog dlg(parent ? parent : GetOCPNCanvasWindow(), *this);
    m_PreferencesDialog = &dlg;
    dlg.LoadConfig();
#ifdef __OCPN__ANDROID__
    dlg.GetHandle()->setStyleSheet( qtStyleSheet);
    dlg.Centre( wxBOTH );
#endif
    DimeWindow(&dlg);

    dlg.ShowModal();
    dlg.SaveConfig();
    m_PreferencesDialog = NULL;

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
        DimeWindow(m_PreferencesDialog);
    }
}

wxString statusbar_pi::ColorSchemeName()
{
    switch(m_ColorScheme) {
    case PI_GLOBAL_COLOR_SCHEME_RGB:   return _T("RGB");
    case PI_GLOBAL_COLOR_SCHEME_DAY:   return _T("DAY");
    case PI_GLOBAL_COLOR_SCHEME_DUSK:  return _T("DUSK");
    case PI_GLOBAL_COLOR_SCHEME_NIGHT: return _T("NIGHT");
    default: return _T("UNKNOWN");
    }
}

int statusbar_pi::GetYPosition()
{
    StatusbarConfig &c = m_config;
    if(c.YPosition == -100)
        c.YPosition = GetChartbarHeight();

    return c.YPosition;
}

bool statusbar_pi::LoadConfig(void)
{
    wxFileConfig *pConf = GetOCPNConfigObject();

    if(!pConf)
        return false;

    StatusbarConfig &c = m_config;

    pConf->SetPath( _T("/PlugIns/StatusBar") );

    wxString colorstr = "rgba(50, 0, 103, 1.000)";
    pConf->Read( _T("Color")+ColorSchemeName(), &colorstr, colorstr );
    c.color = wxColour(colorstr);

    wxString colorstrbg = "rgba(56, 228, 28, 1.000)";
    pConf->Read( _T("ColorBG")+ColorSchemeName(), &colorstrbg, colorstrbg );
    c.bgcolor = wxColour(colorstrbg);

    pConf->Read( _T("XPosition"), &c.XPosition, 0 );
    pConf->Read( _T("YPosition"), &c.YPosition, -100 );

    int fontsize, fontweight;
    wxString fontfacename;
    pConf->Read( _T("FontSize"), &fontsize, 18 );
    pConf->Read( _T("FontWeight"), &fontweight, wxFONTWEIGHT_NORMAL);
    pConf->Read( _T("FontFaceName"), &fontfacename, wxEmptyString );
    if(fontsize < MIN_FONT_SIZE)
        fontsize = MIN_FONT_SIZE;

    c.font = wxFont(fontsize, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, (wxFontWeight)fontweight, false, fontfacename);

    pConf->Read( _T("DisplayString"), &c.DisplayString, DefaultString );

    return true;
}

static wxString ColorFormat(wxColour c)
{
    return wxString::Format(wxT("rgba(%d, %d, %d, %s)"),
                            c.Red(), c.Green(), c.Blue(),
                            wxString::FromCDouble(c.Alpha() / 255., 3));
}

bool statusbar_pi::SaveConfig(void)
{
    wxFileConfig *pConf = GetOCPNConfigObject();

    if(!pConf)
        return false;

    StatusbarConfig &c = m_config;

    pConf->SetPath( _T("/PlugIns/StatusBar") );

    pConf->Write( _T("Color")+ColorSchemeName(), ColorFormat(c.color) );
    pConf->Write( _T("ColorBG")+ColorSchemeName(), ColorFormat(c.bgcolor) );

    pConf->Write( _T("XPosition"), c.XPosition );
    pConf->Write( _T("YPosition"), c.YPosition );

    pConf->Write( _T("FontSize"), c.font.GetPointSize() );
    pConf->Write( _T("FontWeight"), (int)c.font.GetWeight() );
    pConf->Write( _T("FontFaceName"), c.font.GetFaceName() );

    pConf->Write( _T("DisplayString"), c.DisplayString );

	return true;
}

void statusbar_pi::OnRefreshTimer( wxTimerEvent & )
{
    RefreshCanvases();
}
