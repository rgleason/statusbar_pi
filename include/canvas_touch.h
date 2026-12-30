// Lets a finger drag something that the plugin draws on the chart of Android.
//
// There OpenCPN takes a finger that moves as a pan of the chart, and plugins do
// not get these movements. This watches Qt's events of the chart windows, and
// keeps those that the plugin wants. On other systems it does nothing: there
// MouseEventHook gets everything.

#ifndef CANVAS_TOUCH_H_
#define CANVAS_TOUCH_H_

#include <functional>
#include <memory>

#include <wx/wx.h>

class CanvasTouch {
public:
  // In coordinates of the chart window
  struct Handler {
    // True: this touch is for the plugin, and what follows until its end
    std::function<bool(wxWindow* canvas, const wxPoint& at)> press;
    std::function<void(const wxPoint& at)> move;
    std::function<void()> release;
  };

  explicit CanvasTouch(const Handler& handler);
  ~CanvasTouch();
  // Can be called often: does nothing for a window that is watched already
  void Watch(wxWindow* canvas);

private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

#endif  // CANVAS_TOUCH_H_
