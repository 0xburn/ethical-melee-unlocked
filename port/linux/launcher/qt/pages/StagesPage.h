// The Stages page (Windows launcher_skin_stages.inl): people's custom stages to look at, rate, download and play, and
// your own to upload. Its data is the shared port/app/launcher_stages.cpp. It fills the page between the sidebar and
// the friends rail, in the canvas's own scale.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "launcher_stages.h"

#include <QHash>
#include <QPixmap>
#include <QRectF>
#include <QVector>
#include <QWidget>

#include <functional>
#include <vector>

class QLineEdit;
class QPainter;
class QPlainTextEdit;
class QTimer;

namespace pages {

class StagesPage : public QWidget {
  Q_OBJECT
 public:
  explicit StagesPage(QWidget* parent = nullptr);
  std::function<void()> on_play, on_connect;
  std::function<void(const QString&)> on_say;
  void shown();                       // the page was opened: the first time it loads the list
  void refresh();                     // the core woke the window: draw what changed
  void trigger(int act, int arg);     // as a click on it (tests)

 protected:
  void paintEvent(QPaintEvent*) override;
  void resizeEvent(QResizeEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void wheelEvent(QWheelEvent*) override;
  void leaveEvent(QEvent*) override;

 private:
  struct Hit { QRectF r; int act, arg; };
  double scale() const;
  bool hot(int act, int arg) const { return hot_act_ == act && hot_arg_ == arg; }
  void hit(const QRectF& r, int act, int arg) { hits_.push_back({r, act, arg}); }
  void load();
  void place(QWidget* w, const QRectF& r, bool on);
  void frame_button(QPainter& p, const QRectF& r, const QString& label, double n, int act, int arg, bool dark = false);
  void outline_button(QPainter& p, const QRectF& r, const QString& label, bool accent, int act, int arg);
  bool picture(QPainter& p, const QString& key, const std::string& jpeg, const QRectF& r, double radius);
  void picture_of(QPainter& p, const launcher::stages::Card& c, const QRectF& r, double radius);
  void bar(QPainter& p, const QRectF& r, int percent);
  void card(QPainter& p, const launcher::stages::Card& s, int i, double x, double y);
  void detail(QPainter& p, const launcher::stages::View& v, double W, double H);
  void upload(QPainter& p, const launcher::stages::View& v, double W, double H);
  void pick(int n);

  QLineEdit* search_ = nullptr;
  QLineEdit* name_ = nullptr;
  QPlainTextEdit* about_ = nullptr;
  QTimer* wait_ = nullptr;            // the search waits for the typing to stop
  QVector<Hit> hits_;
  int hot_act_ = -1, hot_arg_ = 0;
  std::vector<std::string> ids_;
  QHash<QString, QPixmap> pics_;
  QRectF area_, mine_area_;
  double scroll_ = 0, scroll_max_ = 0;
  int tab_ = 0, sure_ = -1, named_ = -1;
  bool asked_ = false;
  bool up_open_ = false; int up_pick_ = -1, up_skip_ = 0;
  std::vector<launcher::stages::Local> mine_;
};

}  // namespace pages
