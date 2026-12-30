/**
 * @file src/duoshine_screen.h
 * @brief DuoShine: a screen made for the device, in place of the TV for as long as somebody plays on it.
 *
 * In Gaming Mode only, and only after the player allowed it (`duoshine screen on`, or the switch in the panel). Then Gaming
 * Mode is drawn by the Gamescope that comes with DuoShine, on the TV as usual, and it can change to another screen and back
 * while a game runs.
 */
#pragma once

// standard includes
#include <chrono>
#include <string>

namespace rtsp_stream {
  struct launch_session_t;
}

namespace duoshine::screen {
  enum class state_e {
    impossible,  ///< not on this PC
    off,  ///< possible, but not allowed
    restart,  ///< allowed, and Gaming Mode has to start anew for it
    ready
  };
  state_e state();
  /// As a client is told. Empty if it is impossible.
  std::string state_name();

  /// Before a game is started or joined: takes the screen that the client asked for.
  void prepare(const rtsp_stream::launch_session_t &session);
  /// Somebody plays.
  void playing();
  /**
   * @brief How long the device's screen is kept after the last stream has ended: for a minute if the connection was lost, and
   * next to not at all if the device left. A device that says when it leaves for good (`duoLeaves`) and hasn't is only
   * starting over, and is waited for a while.
   * @param lost The connection broke.
   * @param says_leaving The device says when it leaves for good.
   * @param left It has said so.
   */
  std::chrono::seconds kept_for(bool lost, bool says_leaving, bool left);
  /// Nobody plays any more. The PC gets its own screen back after this long, unless somebody plays again.
  void over(std::chrono::seconds wait);
  /// The PC's own screen, now.
  void give_back();
  /// The same when DuoShine starts, which may have been interrupted in the middle of a game.
  void reset();

  /// While playing: another screen, or another brightness. Returns why not, or nothing.
  std::string change(bool own, int nits, int width, int height, int fps);
  /// While playing: the screen follows what the client wants to see. Returns whether it is the device's own.
  bool follow(int width, int height, int fps);
  bool in_use();
  /// How bright the device's screen gets, 0 if it didn't say.
  int nits();
}  // namespace duoshine::screen
