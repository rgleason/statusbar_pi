// Finds, adds and removes items of a Display String: see display_items.h

#include "display_items.h"

#include <cstring>
#include <vector>

#include <wx/intl.h>

namespace display_items {

static const Item items[] = {
    {SHIP, wxTRANSLATE("Position"), "ABCDEFGH",
     "Ship %02A %2.4B %D   %02E %2.4F %H",
     "Ship %02A %02B %02.1C %D   %02E %02F %02.1G %H"},
    {SHIP, wxTRANSLATE("Speed (SOG)"), "I", "SOG %.2I", NULL},
    {SHIP, wxTRANSLATE("Course (COG)"), "J", "COG %03J", NULL},
    {SHIP, wxTRANSLATE("True heading"), "K", "HDT %03K", NULL},
    {SHIP, wxTRANSLATE("Magnetic heading"), "L", "HDM %03L", NULL},
    {CURSOR, wxTRANSLATE("Position"), "OPQRSTUV",
     "Cursor %02O %2.4P %R   %02S %2.4T %V",
     "Cursor %02O %02P %02.1Q %R   %02S %02T %02.1U %V"},
    {CURSOR, wxTRANSLATE("Bearing from ship"), "W", "BRG %03W", NULL},
    {CURSOR, wxTRANSLATE("Distance"), "X", "DST %.1X", NULL},
    {CURSOR, wxTRANSLATE("Distance, great circle"), "Y", "GC %.1Y", NULL},
    {OTHER, wxTRANSLATE("Chart scale"), "Z", "Scale %Z", NULL},
    {OTHER, wxTRANSLATE("Chart rotation"), "a", "ROT %.0a", NULL},
    {OTHER, wxTRANSLATE("Date"), "d", "%d", NULL},
    {OTHER, wxTRANSLATE("Time"), "t", "%t", NULL},
    {OTHER, wxTRANSLATE("Time zone"), "z", "%z", NULL},
    {OTHER, wxTRANSLATE("Frames per second"), "f", "FPS %.0f", NULL},
};

int Count() { return (int)WXSIZEOF(items); }
const Item& Get(int item) { return items[item]; }

namespace {

// A character, a \ with what follows it, or a complete code
struct Unit {
  wxString raw;
  char code;  // 0 for text
};

// Part of the string between line ends or two and more spaces
struct Part {
  std::vector<Unit> units;
  wxString after;  // what separates it from the next one
};

bool In(const char* codes, char code) {
  return code && std::strchr(codes, code) != NULL;
}

bool Known(char code) {
  for (const Item& item : items)
    if (In(item.codes, code)) return true;
  return false;
}

std::vector<Unit> Units(const wxString& s) {
  std::vector<Unit> units;
  for (size_t i = 0; i < s.length();) {
    size_t end = i + 1;
    char code = 0;
    if (s[i] == '\\' && end < s.length()) {
      end++;
    } else if (s[i] == '%') {
      while (end < s.length() &&
             ((s[end] >= '0' && s[end] <= '9') || s[end] == '.'))
        end++;
      if (end < s.length()) {
        const wxUniChar::value_type c = s[end].GetValue();
        if (c < 128 && Known((char)c)) code = (char)c;
        end++;
      }
    }
    Unit unit = {s.Mid(i, end - i), code};
    units.push_back(unit);
    i = end;
  }
  return units;
}

bool IsLineEnd(const Unit& unit) {
  return unit.raw == "\\n" || unit.raw == "\n";
}

bool HasLineEnd(const wxString& separator) {
  return separator.Contains("\\n") || separator.Contains("\n");
}

// The first one can be empty, if the string starts with a separator
std::vector<Part> Split(const wxString& s) {
  const std::vector<Unit> units = Units(s);
  std::vector<Part> parts(1);
  for (size_t i = 0; i < units.size();) {
    size_t end = i;
    bool lineEnd = false;
    wxString space;
    for (; end < units.size() &&
           (units[end].raw == " " || IsLineEnd(units[end]));
         end++) {
      lineEnd = lineEnd || IsLineEnd(units[end]);
      space += units[end].raw;
    }
    if (lineEnd || end - i >= 2) {
      parts.back().after = space;
      parts.push_back(Part());
      i = end;
    } else {
      parts.back().units.push_back(units[i++]);
    }
  }
  if (parts.size() > 1 && parts.back().units.empty()) parts.pop_back();
  return parts;
}

wxString Join(const std::vector<Part>& parts) {
  wxString s;
  for (const Part& part : parts) {
    for (const Unit& unit : part.units) s += unit.raw;
    s += part.after;
  }
  return s;
}

bool Has(const Part& part, const char* codes) {
  for (const Unit& unit : part.units)
    if (In(codes, unit.code)) return true;
  return false;
}

}  // namespace

bool Has(const wxString& display, int item) {
  for (const Unit& unit : Units(display))
    if (In(items[item].codes, unit.code)) return true;
  return false;
}

wxString Add(const wxString& display, int item, bool seconds) {
  if (Has(display, item)) return display;
  const Item& added = items[item];
  const wxString text(seconds && added.textSeconds ? added.textSeconds
                                                   : added.text);
  const wxString space("   ");
  std::vector<Part> parts = Split(display);
  Part part;
  part.units = Units(text);

  // Behind the item that is before it in the list, wherever the user has it
  for (int before = item - 1; before >= 0; before--)
    for (size_t i = parts.size(); i-- > 0;)
      if (Has(parts[i], items[before].codes)) {
        part.after = parts[i].after;
        parts[i].after = space;
        parts.insert(parts.begin() + i + 1, part);
        return Join(parts);
      }
  for (int next = item + 1; next < Count(); next++)
    for (size_t i = 0; i < parts.size(); i++)
      if (Has(parts[i], items[next].codes)) {
        part.after = space;
        parts.insert(parts.begin() + i, part);
        return Join(parts);
      }
  if (display.empty()) return text;
  if (parts.back().after.empty()) parts.back().after = space;
  return Join(parts) + text;
}

wxString Remove(const wxString& display, int item) {
  std::vector<Part> parts = Split(display);
  for (size_t i = 0; i < parts.size();) {
    if (!Has(parts[i], items[item].codes)) {
      i++;
      continue;
    }
    // The text before a code, up to the code before that, is its label
    std::vector<Unit> kept, label;
    bool others = false;
    for (const Unit& unit : parts[i].units) {
      label.push_back(unit);
      if (!unit.code) continue;
      if (!In(items[item].codes, unit.code)) {
        kept.insert(kept.end(), label.begin(), label.end());
        others = true;
      }
      label.clear();
    }
    if (others) {
      kept.insert(kept.end(), label.begin(), label.end());
      if (kept.front().raw == " ") kept.erase(kept.begin());
      parts[i].units = kept;
      i++;
      continue;
    }
    // Nothing else in this part. Of the two separators keep the line end.
    if (i > 0 && (i + 1 == parts.size() || HasLineEnd(parts[i].after)))
      parts[i - 1].after = parts[i].after;
    parts.erase(parts.begin() + i);
  }
  return Join(parts);
}

bool HasPosition(const wxString& display) {
  for (const Unit& unit : Units(display))
    if (In("ABCEFGOPQSTU", unit.code)) return true;
  return false;
}

bool HasSeconds(const wxString& display) {
  for (const Unit& unit : Units(display))
    if (In("CGQU", unit.code)) return true;
  return false;
}

wxString SetSeconds(const wxString& display, bool seconds) {
  std::vector<Part> parts = Split(display);
  for (Part& part : parts)
    for (const char* codes : {"ABC", "EFG", "OPQ", "STU"}) {
      std::vector<Unit>& units = part.units;
      size_t first = units.size(), last = 0;
      for (size_t i = 0; i < units.size(); i++)
        if (In(codes, units[i].code)) {
          if (i < first) first = i;
          last = i;
        }
      if (first == units.size()) continue;
      bool mixed = false;
      wxString degrees = wxString("%02") + codes[0];
      for (size_t i = first; i <= last; i++) {
        if (units[i].code && !In(codes, units[i].code)) mixed = true;
        if (units[i].code == codes[0]) degrees = units[i].raw;
      }
      if (mixed) continue;  // in an order of the user's own
      const wxString text =
          seconds ? degrees + " %02" + codes[1] + " %02.1" + codes[2]
                  : degrees + " %2.4" + codes[1];
      const std::vector<Unit> changed = Units(text);
      units.erase(units.begin() + first, units.begin() + last + 1);
      units.insert(units.begin() + first, changed.begin(), changed.end());
    }
  return Join(parts);
}

}  // namespace display_items
