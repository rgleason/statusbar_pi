// The things that the status bar can show, as the user knows them: "Position"
// and not the six codes for its degrees, minutes and hemispheres. This finds
// them in a Display String, and adds and removes them there. What else the user
// has written in it stays as it is.

#ifndef DISPLAY_ITEMS_H_
#define DISPLAY_ITEMS_H_

#include <wx/string.h>

namespace display_items {

enum Group { SHIP, CURSOR, OTHER, GROUPS };

struct Item {
  Group group;
  const char* name;   // not translated yet
  const char* codes;  // the letters behind the %
  const char* text;   // what is added to the Display String
  const char* textSeconds;  // the same with seconds, or NULL
};

int Count();
// In the order in which they are in a Display String, group by group
const Item& Get(int item);

bool Has(const wxString& display, int item);
// seconds: positions have degrees, minutes and seconds, else decimal minutes
wxString Add(const wxString& display, int item, bool seconds);
wxString Remove(const wxString& display, int item);

bool HasPosition(const wxString& display);
bool HasSeconds(const wxString& display);
// Changes the positions that are in it
wxString SetSeconds(const wxString& display, bool seconds);

}  // namespace display_items

#endif  // DISPLAY_ITEMS_H_
