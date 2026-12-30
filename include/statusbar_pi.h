/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  Status Bar Plugin
 * Author:   Sean D'Epagnier
 *
 ***************************************************************************
 *   Copyright (C) 2015 by Sean D'Epagnier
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

#ifndef _STATUSBARPI_H_
#define _STATUSBARPI_H_

#include <wx/wx.h>
#include <wx/stopwatch.h>
#include <wx/timer.h>
#include <wx/weakref.h>

#include "version.h"

#define ABOUT_AUTHOR_URL "http://seandepagnier.users.sourceforge.net"

#include <wx/fileconf.h>
#include "ocpn_plugin.h"
#include "defs.h"
#include "canvas_touch.h"

#define STATUSBAR_TOOL_POSITION -1          // Request default positioning of toolbar tool

// Position that follows the height of OpenCPN's chart bar
#define AUTOMATIC_POSITION -100

struct StatusbarConfig
{
    wxColour color, bgcolor;
    
    int XPosition, YPosition;

    wxFont font;

    wxString DisplayString;
    bool vertical;      // each group of the text on its own line
};

class statusbar_pi;
class StatusbarPrefsDialog : public StatusbarPrefsDialogBase
{
public:
    StatusbarPrefsDialog( wxWindow *parent, statusbar_pi &plugin );

    void LoadConfig();
    void SaveConfig();
    // The plugin has stopped, but this window can not be deleted yet
    void Abandon() { m_statusbar_pi = nullptr; }

    using StatusbarPrefsDialogBase::SetUp;
    using StatusbarPrefsDialogBase::SetSchemeColours;

protected:
    void OnChanged() override;
    void OnFont() override;
    void OnBuiltinString( int selection ) override;
    void OnSelectItems() override;
    void OnAboutAuthor() override;

private:
    void Finish();

    statusbar_pi *m_statusbar_pi;
    bool m_automaticY;      // the position follows OpenCPN's chart bar
    int m_shownY;
};

//----------------------------------------------------------------------------------------------------------
//    The PlugIn Class Definition
//----------------------------------------------------------------------------------------------------------

class piDC;
class statusbar_pi : public wxEvtHandler, public opencpn_plugin_118
{
public:
    statusbar_pi( void *ppimgr );
    ~statusbar_pi();

//  The required PlugIn Methods
    int Init( void );
    bool DeInit( void );

    int GetAPIVersionMajor();
    int GetAPIVersionMinor();
    int GetPlugInVersionMajor();
    int GetPlugInVersionMinor();
    int GetPlugInVersionPatch();
    int GetPlugInVersionPost();
    wxBitmap *GetPlugInBitmap();
    wxString GetCommonName();
    wxString GetShortDescription();
    wxString GetLongDescription();

    wxString StatusString(PlugIn_ViewPort *vp);

    bool RenderOverlay(wxDC &dc, PlugIn_ViewPort *vp);
    bool RenderGLOverlay(wxGLContext *pcontext, PlugIn_ViewPort *vp);
    void Render(piDC &dc, PlugIn_ViewPort *vp);
    void SetCursorLatLon(double lat, double lon);
    void SetPositionFixEx(PlugIn_Position_Fix_Ex &pfix);
    void ShowPreferencesDialog( wxWindow* parent );
    void PreferencesClosed();
    void SetColorScheme(PI_ColorScheme cs);
    bool MouseEventHook(wxMouseEvent &event) override;

    // The two icons at the upper right end of the status bar: a menu that opens
    // the preferences, and a dot to drag the status bar with. In pixels of the
    // chart, for a chart of this size; always inside it.
    wxRect IconArea(const wxSize &chart) const;

    // redraw every chart canvas
    void RefreshCanvases();

    // Where the status bar is, also when it follows the chart bar
    int GetYPosition() const;

    StatusbarConfig m_config;

private:
    // The text as an image with an alpha channel. Kept until it changes.
    const wxImage &TextImage(const wxString &text, const wxFont &font,
                             const wxColour &color);

    enum Icon { NO_ICON, MENU_ICON, DOT_ICON };
    Icon IconAt(const wxPoint &at, const wxSize &chart) const;
    // Mouse or finger, in coordinates of the window of the chart
    bool Press(wxWindow *canvas, const wxPoint &at);
    void Move(const wxPoint &at);
    void Release();
    void MoveBar(const wxPoint &topright);      // in pixels of the chart
    wxPoint BarPosition(const wxSize &chart) const;
    const wxImage &IconImage(const wxColour &color, const wxColour &back);

    bool LoadConfig( void );
    bool SaveConfig( void );

    wxString ColorSchemeName();

    void OnRefreshTimer( wxTimerEvent & );

    wxStopWatch m_LastRefresh;      // time since the last render
    bool m_bRendered;
    wxTimer m_TimeRefreshTimer, m_DateRefreshTimer, m_CursorRefreshTimer;

    wxSize m_barSize;           // as it was drawn last, 0 if it was not
    wxSize m_iconSize;          // of one icon with the space around it
    Icon m_pressed;             // what the mouse or finger holds now
    bool m_moved;
    bool m_placing;             // the dot was tapped: the next tap moves the bar
    wxWindow *m_pressCanvas;
    wxPoint m_pressAt, m_barAt; // when it was pressed: there, and the upper right
                                // corner of the status bar, in pixels of the chart
    wxLongLong m_released;
    wxTimer m_PlaceTimer;
    std::unique_ptr<CanvasTouch> m_touch;
    wxImage m_iconImage;
    wxString m_iconKey;

    wxWeakRef<StatusbarPrefsDialog> m_PreferencesDialog;

    double m_cursor_lat, m_cursor_lon;
    PlugIn_Position_Fix_Ex lastfix;

    PI_ColorScheme m_ColorScheme;
    wxColour m_loadedColor, m_loadedBackground;
    bool m_unscaledFont;        // the font size is one of version 1.1.18 or older

    wxBitmap m_panelBitmap;     // icon in OpenCPN's list of plugins

    wxImage m_textImage;
    wxString m_imageText;
    wxFont m_imageFont;
    wxColour m_imageColor;
};

#endif
