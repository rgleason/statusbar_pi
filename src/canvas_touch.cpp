// A finger on the chart of Android: see canvas_touch.h

#include "canvas_touch.h"

#ifdef __OCPN__ANDROID__

#include <vector>

// Not QMouseEvent or QTouchEvent: the Qt of the Android builds lacks headers
// that those need.
#include <QtCore/QEvent>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtWidgets/QWidget>

namespace {

class Filter : public QObject {
public:
  Filter(wxWindow* canvas, QWidget* widget, const CanvasTouch::Handler& handler)
      : QObject(widget), m_canvas(canvas), m_widget(widget),
        m_handler(handler), m_active(false), m_timer(0) {
    widget->installEventFilter(this);
  }
  ~Filter() {
    if (m_timer) Pan(true);
  }
  QWidget* Widget() const { return m_widget; }

protected:
  bool eventFilter(QObject*, QEvent* event) override {
    switch (event->type()) {
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonDblClick:
        if (!m_handler.press(m_canvas, At())) return false;
        m_active = true;
        m_last = wxGetLocalTimeMillis();
        // Or Qt makes a pan of it, and the rest is lost
        Pan(false);
        if (!m_timer) m_timer = startTimer(200);
        return true;
      case QEvent::MouseMove:
        if (!m_active) return false;
        m_last = wxGetLocalTimeMillis();
        m_handler.move(At());
        return true;
      case QEvent::MouseButtonRelease:
        if (!m_active) return false;
        m_active = false;
        m_handler.release();
        return true;
      default:
        return false;
    }
  }

  // Gives the pan back to the chart, a moment after the finger is gone. Also if
  // the end of the touch never arrives.
  void timerEvent(QTimerEvent*) override {
    if (m_active) {
      if (wxGetLocalTimeMillis() - m_last < 5000) return;
      m_active = false;
      m_handler.release();
    }
    killTimer(m_timer);
    m_timer = 0;
    Pan(true);
  }

private:
  wxPoint At() const { return m_canvas->ScreenToClient(::wxGetMousePosition()); }

  void Pan(bool on) {
    QWidget* parent = m_widget->parentWidget();
    for (QWidget* widget : {m_widget, parent}) {
      if (!widget || (widget == parent && parent != m_canvas->GetHandle()))
        continue;
      if (on)
        widget->grabGesture(Qt::PanGesture);
      else
        widget->ungrabGesture(Qt::PanGesture);
    }
  }

  wxWindow* m_canvas;
  QWidget* m_widget;
  CanvasTouch::Handler m_handler;
  bool m_active;
  int m_timer;
  wxLongLong m_last;
};

}  // namespace

struct CanvasTouch::Impl {
  Handler handler;
  std::vector<QPointer<QObject>> filters;  // Qt deletes them with the windows

  void Add(wxWindow* canvas, wxWindow* window) {
    QWidget* widget = static_cast<QWidget*>(window->GetHandle());
    if (!widget) return;
    for (const QPointer<QObject>& filter : filters)
      if (filter && filter->parent() == widget) return;
    filters.push_back(QPointer<QObject>(new Filter(canvas, widget, handler)));
  }
};

CanvasTouch::CanvasTouch(const Handler& handler) : m_impl(new Impl) {
  m_impl->handler = handler;
}

CanvasTouch::~CanvasTouch() {
  // Before the code of the plugin is unloaded
  for (const QPointer<QObject>& filter : m_impl->filters) delete filter.data();
}

void CanvasTouch::Watch(wxWindow* canvas) {
  if (!canvas) return;
  m_impl->Add(canvas, canvas);
  // With OpenGL another window covers it
  for (wxWindow* child : canvas->GetChildren())
    if (!child->IsTopLevel() && child->GetSize() == canvas->GetClientSize())
      m_impl->Add(canvas, child);
}

#else

struct CanvasTouch::Impl {};
CanvasTouch::CanvasTouch(const Handler&) {}
CanvasTouch::~CanvasTouch() {}
void CanvasTouch::Watch(wxWindow*) {}

#endif
