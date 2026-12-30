#include "scheme_colors.h"

#include <cmath>

namespace {

// OpenCPN uses the same for its background colours
double Dimming(PI_ColorScheme cs) {
  switch (cs) {
    case PI_GLOBAL_COLOR_SCHEME_DUSK: return 0.5;
    case PI_GLOBAL_COLOR_SCHEME_NIGHT: return 0.25;
    default: return 1;
  }
}

wxColour Darker(const wxColour& c, double part) {
  return wxColour((unsigned char)std::lround(c.Red() * part),
                  (unsigned char)std::lround(c.Green() * part),
                  (unsigned char)std::lround(c.Blue() * part), c.Alpha());
}

// Brightness as the eye sees it, 0.05 to 1.05, as in the web accessibility
// guidelines
double Brightness(const wxColour& c, double opacity = 1) {
  auto part = [opacity](int value) {
    return std::pow(value * opacity / 255.0, 2.2);
  };
  return 0.05 + 0.2126 * part(c.Red()) + 0.7152 * part(c.Green()) +
         0.0722 * part(c.Blue());
}

}  // namespace

bool IsDarkScheme(PI_ColorScheme cs) { return Dimming(cs) < 1; }

double ReadingContrast(const wxColour& text, const wxColour& background) {
  const double a = Brightness(text);
  const double b = Brightness(background, background.Alpha() / 255.0);
  return a > b ? a / b : b / a;
}

wxColour DimmedBackground(const wxColour& day, PI_ColorScheme cs) {
  return Darker(day, Dimming(cs));
}

wxColour DimmedText(const wxColour& day, const wxColour& background,
                    PI_ColorScheme cs) {
  const double enough = 4;  // for text that is as large as the status bar's
  const wxColour text = Darker(day, Dimming(cs));
  if (!IsDarkScheme(cs) || ReadingContrast(text, background) >= enough)
    return text;
  // Black on a background that is still light, else the darkest grey that will do
  const wxColour black(0, 0, 0, day.Alpha());
  if (ReadingContrast(black, background) >= enough) return black;
  int grey = 40;
  const double back = Brightness(background, background.Alpha() / 255.0);
  while (grey < 255 && Brightness(wxColour(grey, grey, grey)) < enough * back)
    grey++;
  return wxColour(grey, grey, grey, day.Alpha());
}
