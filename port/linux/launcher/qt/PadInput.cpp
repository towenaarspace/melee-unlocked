// SPDX-License-Identifier: GPL-2.0-or-later
#include "PadInput.h"
#include "launcher_core.h"

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
constexpr uint16_t kDL = 0x0001, kDR = 0x0002, kDD = 0x0004, kDU = 0x0008, kA = 0x0100, kB = 0x0200, kStart = 0x1000;
constexpr qint64 kHandShownFor = 4000;   // the hand stays this long after the controller last moved it (Windows)

QImage image_of(const core::look::Image& im) {
  if (im.w <= 0 || im.h <= 0 || im.bgra.size() < size_t(im.w) * im.h) return {};
  QImage q(reinterpret_cast<const uchar*>(im.bgra.data()), im.w, im.h, QImage::Format_ARGB32);
  return q.convertToFormat(QImage::Format_ARGB32_Premultiplied);   // copies
}
// The character select hand, shaded by its own grey as Windows draws it; a plain pointer without a disc.
QImage hand_image(int pose) {
  const auto art = core::look::melee_art();
  QImage im = image_of(art->hand_pose[pose]);
  if (im.isNull()) im = image_of(art->hand);
  if (!im.isNull()) return im;
  QImage p(32, 48, QImage::Format_ARGB32_Premultiplied);
  p.fill(Qt::transparent);
  QPainter g(&p);
  g.setRenderHint(QPainter::Antialiasing);
  g.setPen(QPen(QColor(22, 27, 42), 2));
  g.setBrush(QColor(240, 240, 240));
  g.drawPolygon(QPolygonF({{2, 2}, {2, 36}, {11, 28}, {18, 44}, {24, 41}, {17, 26}, {29, 26}}));
  return p;
}
}  // namespace

// Drawn over the whole window, never in the way of the mouse.
class HandOverlay : public QWidget {
 public:
  HandOverlay(QWidget* parent, PadInput* pad) : QWidget(parent), pad_(pad) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    hide();
  }
  void paintEvent(QPaintEvent*) override {
    const int pose = (pad_->last_ & kA) ? 1 : 0;
    if (cache_[pose].isNull()) cache_[pose] = hand_image(pose);
    const QImage& im = cache_[pose];
    if (im.isNull()) return;
    const double h = 56, w = h * im.width() / im.height();
    if (tip_ < 0) {   // the pointing pose's topmost inked pixel sits on the pointer, in every pose
      const QImage& p0 = cache_[0].isNull() ? im : cache_[0];
      tip_ = p0.width() / 3.0 / p0.width();
      for (int y = 0; y < p0.height() && tip_ == p0.width() / 3.0 / p0.width(); ++y)
        for (int x = 0; x < p0.width(); ++x)
          if (qAlpha(p0.pixel(x, y)) > 128) { tip_ = double(x) / p0.width(); break; }
    }
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(pad_->hand_.x() - tip_ * w, pad_->hand_.y() - 2, w, h), im);
  }

 private:
  PadInput* pad_;
  QImage cache_[2];
  double tip_ = -1;
};

PadInput::PadInput(QWidget* window) : QObject(window), window_(window) {
  overlay_ = new HandOverlay(window, this);
  since_used_.start();
  qApp->installEventFilter(this);
  connect(&timer_, &QTimer::timeout, this, [this] { poll(); });
  timer_.start(8);
}

PadInput::~PadInput() { if (active_) core::pad::set_active(false); }

bool PadInput::hand_shown() const { return used_ && since_used_.elapsed() < kHandShownFor; }

bool PadInput::eventFilter(QObject* watched, QEvent* event) {
  // Only the user's own mouse: the hand's clicks are sent with sendEvent and are not spontaneous.
  const QEvent::Type t = event->type();
  if (used_ && event->spontaneous() && (t == QEvent::MouseMove || t == QEvent::MouseButtonPress || t == QEvent::Wheel)) {
    used_ = false;
    if (overlay_->isVisible()) overlay_->hide();
  }
  return QObject::eventFilter(watched, event);
}

void PadInput::feed(bool ok, uint16_t buttons, float x, float y, float cx, float cy) {
  testing_ = true;
  if (ok) step(buttons, x, y, cx, cy);
}

void PadInput::poll() {
  if (testing_) return;
  // In front (the launcher or one of its menus and dialogs) and no game: the controller drives the launcher.
  // Any game anywhere gets the adapter (Windows any_game_window), looked for twice a second.
  if (!game_checked_.isValid() || game_checked_.elapsed() > 500) { game_checked_.restart(); game_open_ = core::game::running_anywhere(false); }
  const bool want = QApplication::activeWindow() != nullptr && !game_open_;
  if (want != active_) {
    active_ = want;
    core::pad::set_active(want);
    if (!want) { last_ = 0; overlay_->hide(); }
  }
  if (!active_) return;
  const auto s = core::pad::read();
  if (s.ok) step(s.buttons, s.x, s.y, s.cx, s.cy);
  else if (overlay_->isVisible() && !hand_shown()) overlay_->hide();
}

QWidget* PadInput::target_at(QPointF* local) const {
  const QPoint at = hand_.toPoint();
  QWidget* w = window_->childAt(at);   // skips the overlay (transparent for the mouse)
  if (!w) w = window_;
  *local = w->mapFrom(window_, hand_);
  return w;
}

void PadInput::mouse(QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons held) {
  QPointF local;
  QWidget* w = target_at(&local);
  if (type == QEvent::MouseButtonRelease && pressed_on_) {   // the release goes where the press went, as the mouse's does
    w = pressed_on_;
    local = w->mapFrom(window_, hand_);
  }
  if (type == QEvent::MouseButtonPress) pressed_on_ = w;
  QMouseEvent e(type, local, window_->mapFromGlobal(window_->mapToGlobal(hand_)), window_->mapToGlobal(hand_), button, held,
                Qt::NoModifier);
  QApplication::sendEvent(w, &e);
  if (type == QEvent::MouseButtonRelease) pressed_on_ = nullptr;
}

void PadInput::key(int k, QWidget* to) {
  if (!to) return;
  QKeyEvent down(QEvent::KeyPress, k, Qt::NoModifier), up(QEvent::KeyRelease, k, Qt::NoModifier);
  QApplication::sendEvent(to, &down);
  if (to) QApplication::sendEvent(to, &up);
}

// Tests with a real controller: MELEE_LAUNCHER_TEST and MELEE_LAUNCHER_TEST_PADLOG=<folder> log each press (the hand,
// the widget under it) to stderr and save a picture of the window shortly after each A press.
void PadInput::trace(uint16_t pressed) {
  static const QString dir = (std::getenv("MELEE_LAUNCHER_TEST") && std::getenv("MELEE_LAUNCHER_TEST_PADLOG"))
                                 ? QString::fromLocal8Bit(std::getenv("MELEE_LAUNCHER_TEST_PADLOG")) : QString();
  if (dir.isEmpty() || !pressed) return;
  static int n = 0;
  QPointF local;
  QWidget* w = target_at(&local);
  QWidget* front = QApplication::activePopupWidget() ? QApplication::activePopupWidget() : QApplication::activeModalWidget();
  std::fprintf(stderr, "pad: press 0x%04x hand %.0f,%.0f on %s%s%s\n", pressed, hand_.x(), hand_.y(), w->metaObject()->className(),
               front && front != window_ ? " (in front: " : "", front && front != window_ ? front->metaObject()->className() : "");
  if (!(pressed & kA)) return;
  const QString file = QDir(dir).filePath(QString("pad-%1.png").arg(++n, 3, 10, QChar('0')));
  QTimer::singleShot(400, window_, [this, file] { window_->grab().save(file); std::fprintf(stderr, "pad: saved %s\n", qPrintable(file)); });
}

void PadInput::step(uint16_t buttons, float x, float y, float cx, float cy) {
  if (on_buttons_) on_buttons_(buttons);
  const uint16_t pressed = buttons & ~last_, released = last_ & ~buttons;
  last_ = buttons;
  trace(pressed);
  auto curve = [](float v) { const float a = std::abs(v); return a < 0.18f ? 0.0f : std::copysign((a - 0.18f) / 0.82f * (a - 0.18f) / 0.82f, v); };

  // A menu or a dialog of the launcher's in front: the arrow keys, Enter and Escape.
  QWidget* front = QApplication::activePopupWidget();
  if (!front) front = QApplication::activeModalWidget();
  if (front && front != window_) {
    overlay_->hide();
    QWidget* to = front->focusWidget() ? front->focusWidget() : front;
    if (pressed & (kA | kStart)) key(Qt::Key_Return, to);
    if (pressed & kB) key(Qt::Key_Escape, to);
    int dir = 0;   // 1 up, 2 down, 3 left, 4 right
    if (buttons & kDU || y > 0.6f) dir = 1; else if (buttons & kDD || y < -0.6f) dir = 2;
    else if (buttons & kDL || x < -0.6f) dir = 3; else if (buttons & kDR || x > 0.6f) dir = 4;
    if (!dir) { menu_repeat_ = 0; return; }
    if (menu_repeat_ == 0 || (menu_repeat_ > 40 && menu_repeat_ % 12 == 0)) {   // a press, then held: repeats
      static const int keys[5] = {0, Qt::Key_Up, Qt::Key_Down, Qt::Key_Left, Qt::Key_Right};
      key(keys[dir], to);
    }
    ++menu_repeat_;
    return;
  }

  // The stick (past a small dead zone, faster the further it leans) or the D-pad moves the hand.
  float dx = curve(x), dy = -curve(y);
  if (buttons & kDL) dx -= 0.35f;
  if (buttons & kDR) dx += 0.35f;
  if (buttons & kDU) dy -= 0.35f;
  if (buttons & kDD) dy += 0.35f;
  constexpr float kSpeed = 18;   // logical pixels a poll at full tilt (Windows: 18 at 96 dpi)
  carry_x_ += dx * kSpeed;
  carry_y_ += dy * kSpeed;
  const int mx = int(carry_x_), my = int(carry_y_);
  carry_x_ -= mx;
  carry_y_ -= my;
  // The hand comes back where the mouse pointer is, as on Windows (the hand is the pointer there): ZETETIK 12-18
  // pressed A for Play Melee and the hidden hand, still at its start point, clicked the queue buttons instead.
  const bool was_shown = hand_shown();
  if (!was_shown && (dx || dy || (pressed & (kA | kB | kStart)))) {
    const QPointF at = window_->mapFromGlobal(QCursor::pos());
    if (window_->rect().contains(at.toPoint())) hand_ = at;
  }
  const QPointF before = hand_;
  hand_.setX(std::clamp(hand_.x() + mx, 0.0, double(window_->width() - 1)));
  hand_.setY(std::clamp(hand_.y() + my, 0.0, double(window_->height() - 1)));
  const bool moved = hand_ != before;
  // Only the buttons the launcher uses count as using the controller: a pad whose triggers or other bits flicker at
  // rest (ZETETIK 12-18, Linux) kept the hand shown over the page while the mouse was in use.
  constexpr uint16_t kUsed = kDL | kDR | kDD | kDU | kA | kB | kStart;
  if (moved || ((pressed | released) & kUsed)) { used_ = true; since_used_.restart(); }
  if (moved) mouse(QEvent::MouseMove, Qt::NoButton, (buttons & kA) ? Qt::LeftButton : Qt::NoButton);   // hover
  // A with the hand hidden only shows it: nothing is clicked at a point the player cannot see.
  if (pressed & kA) { if (was_shown) mouse(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton); else held_unseen_ = true; }
  if (released & kA) { if (!held_unseen_) mouse(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton); held_unseen_ = false; }
  QWidget* focus = QApplication::focusWidget() ? QApplication::focusWidget() : window_;
  if (pressed & kB) key(Qt::Key_Escape, focus);
  if (pressed & kStart) key(Qt::Key_Return, focus);
  scroll_ += curve(cy) * 40.0f;   // the C-stick: up scrolls up
  if (std::abs(scroll_) >= 40.0f) {
    const int n = int(scroll_ / 40.0f);
    scroll_ -= n * 40.0f;
    QPointF local;
    QWidget* w = target_at(&local);
    QWheelEvent e(local, window_->mapToGlobal(hand_), QPoint(), QPoint(0, n * 40), Qt::NoButton, Qt::NoModifier,
                  Qt::NoScrollPhase, false);
    QApplication::sendEvent(w, &e);
    if (std::getenv("MELEE_LAUNCHER_TEST") && std::getenv("MELEE_LAUNCHER_TEST_PADLOG"))
      std::fprintf(stderr, "pad: scroll %+d at hand %.0f,%.0f on %s\n", n, hand_.x(), hand_.y(), w->metaObject()->className());
    used_ = true;
    since_used_.restart();
  }
  if (hand_shown()) {
    overlay_->setGeometry(window_->rect());
    if (!overlay_->isVisible()) overlay_->show();
    overlay_->raise();
    overlay_->update();
  } else if (overlay_->isVisible()) {
    overlay_->hide();
  }
}
