#ifndef SCHEME_COLORS_H_
#define SCHEME_COLORS_H_

#include <wx/colour.h>

#include "ocpn_plugin.h"

// Colours of the status bar for dusk and night, made from those for the day.

// Is this scheme one for the dark?
bool IsDarkScheme(PI_ColorScheme cs);

// The background, as dark as OpenCPN makes its charts in this scheme
wxColour DimmedBackground(const wxColour& day, PI_ColorScheme cs);

// The text, dimmed in the same way if it can be read on this background, or
// else a grey that is just light enough
wxColour DimmedText(const wxColour& day, const wxColour& background,
                    PI_ColorScheme cs);

// How well one colour can be read on the other: 1 (not) to 21. The transparency
// of the background is taken into account, over a dark chart.
double ReadingContrast(const wxColour& text, const wxColour& background);

#endif  // SCHEME_COLORS_H_
