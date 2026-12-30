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

#include "version.h"

#define ABOUT_AUTHOR_URL "http://seandepagnier.users.sourceforge.net"

#include <wx/fileconf.h>
#include "ocpn_plugin.h"
#include "defs.h"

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
    StatusbarPrefsDialog( wxWindow *parent, statusbar_pi &_statusbar_pi )
        : StatusbarPrefsDialogBase( parent ),
          m_statusbar_pi(_statusbar_pi), m_automaticY(false), m_shownY(0)
        { }

    void LoadConfig();
    void SaveConfig();

    using StatusbarPrefsDialogBase::SetUp;
    using StatusbarPrefsDialogBase::SetSchemeColours;

protected:
    void OnChanged() override;
    void OnFont() override;
    void OnBuiltinString( int selection ) override;
    void OnDisplayStringInfo() override;
    void OnAboutAuthor() override;

private:
    statusbar_pi &m_statusbar_pi;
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
    void SetColorScheme(PI_ColorScheme cs);

    // redraw every chart canvas
    void RefreshCanvases();

    // Where the status bar is, also when it follows the chart bar
    int GetYPosition() const;

    StatusbarConfig m_config;

private:
    // The text as an image with an alpha channel. Kept until it changes.
    const wxImage &TextImage(const wxString &text, const wxFont &font,
                             const wxColour &color);

    bool LoadConfig( void );
    bool SaveConfig( void );

    wxString ColorSchemeName();

    void OnRefreshTimer( wxTimerEvent & );

    wxStopWatch m_LastRefresh;      // time since the last render
    bool m_bRendered;
    wxTimer m_TimeRefreshTimer, m_DateRefreshTimer, m_CursorRefreshTimer;

    StatusbarPrefsDialog *m_PreferencesDialog;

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
