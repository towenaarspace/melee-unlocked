// SPDX-License-Identifier: GPL-2.0-or-later
// The launcher with a controller (Windows launcher_pad.cpp): the stick or the D-pad moves Melee's hand over the window,
// A clicks what is under it, B is Escape, Start is Enter and the C-stick scrolls. Windows moves the mouse pointer and
// draws the hand in its own top window; Wayland allows neither, so here the hand is drawn over the launcher window and
// the clicks go straight to the widget under it. In a menu or a dialog the D-pad and the stick are the arrow keys.
// The adapter is let go whenever the window is not in front or a game runs, so the game always gets it.
#pragma once
#include <QElapsedTimer>
#include <QEvent>
#include <QPointF>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <cstdint>
#include <functional>

class PadInput : public QObject {
  Q_OBJECT
 public:
  explicit PadInput(QWidget* window);
  ~PadInput() override;
  // Each poll's buttons (GameCube bits), for the easter egg's code.
  void set_on_buttons(std::function<void(uint16_t)> f) { on_buttons_ = std::move(f); }
  // Tests: drive it with a state instead of a controller (core::pad::State's fields).
  void feed(bool ok, uint16_t buttons, float x, float y, float cx, float cy);
  QPointF hand() const { return hand_; }
  bool hand_shown() const;
  // The real mouse moving or clicking hides the hand until the controller is used again (Windows moves the one pointer).
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void poll();
  void step(uint16_t buttons, float x, float y, float cx, float cy);
  void trace(uint16_t pressed);
  QWidget* target_at(QPointF* local) const;
  void mouse(QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons held);
  void key(int k, QWidget* to);

  QWidget* window_;
  QWidget* overlay_;
  QTimer timer_;
  QElapsedTimer since_used_, game_checked_;
  bool game_open_ = false;
  QPointF hand_{240, 120};
  QPointer<QWidget> pressed_on_;
  uint16_t last_ = 0;
  float carry_x_ = 0, carry_y_ = 0, scroll_ = 0;
  int menu_repeat_ = 0;
  bool active_ = false, used_ = false, testing_ = false;
  bool held_unseen_ = false;   // A went down while the hand was hidden: its release clicks nothing either
  std::function<void(uint16_t)> on_buttons_;
  friend class HandOverlay;
};
