/**
 * @file src/duoshine_update.h
 * @brief New versions of DuoShine: looks on GitHub once a day, tells about one, and installs it after a yes.
 *
 * Nothing is ever installed without that yes, and nothing is told or installed while a device is streaming.
 */
#pragma once

// standard includes
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

// lib includes
#include <nlohmann/json.hpp>

// local includes
#include "platform/common.h"

namespace duoshine::update {
  struct release_t {
    std::string version;
    bool prerelease = false;
    std::string notes;  ///< What changed, without the part about installing that every release page has.
    std::string page;
    std::string file;  ///< Where the file for this system is.
    std::int64_t size = 0;
    std::string sha256;  ///< From the list that the maker signed.
  };

  /// Whether `a` is a newer number than `b`. Only numbers such as 1.2.0 count, and 1.2.0-beta.1 for a prerelease of it. A test build, which has none, is older than all.
  bool is_newer(const std::string &a, const std::string &b);

  /// Whether this is one of the addresses that GitHub's releases are at, encrypted. DuoShine visits no other, also when it is sent on to one.
  bool may_visit(const std::string &address);

  /// What changed, from the text of a release page.
  std::string summary(const std::string &text);

  /**
   * @brief Finds the newest version in GitHub's list of releases.
   * @param list GitHub's answer.
   * @param have The version that is running.
   * @param prereleases Whether they count too.
   * @param name The file this system installs. A release without it is passed over.
   * @return Nothing if none is newer.
   * @throws std::exception if the list can't be read.
   */
  std::optional<release_t> newest(const std::string &list, const std::string &have, bool prereleases, const std::string &name);

  /// What the updater needs from the outside, so that tests can stand in for it.
  struct outside_t {
    std::filesystem::path settings;  ///< The file where the choices are kept.
    std::string have;  ///< The version that is running.
    std::string name;  ///< The file this system installs, or nothing if it can't install by itself.
    std::function<std::int64_t()> now;  ///< In seconds.
    std::function<bool()> streaming;
    std::function<std::string()> list;  ///< Gets GitHub's list of releases, or throws.
    std::function<std::optional<std::string>(const std::string &, const std::string &)> file;  ///< Gets a small file of a version, or nothing if it has none, or throws.
    std::function<std::string()> keys;  ///< The public keys whose signatures count.
    std::function<void(const release_t &)> tell;  ///< Called about once a minute while there is one to tell about.
    std::function<void(const release_t &, const std::function<void(int)> &)> install;  ///< Starts it, with the percentage fetched so far, or throws.
    std::function<std::string()> failed;  ///< What went wrong after it was started, if anything did. Says so once.
  };

  class updater_t {
  public:
    explicit updater_t(outside_t outside);

    /// For the settings page, the panel and the `duoshine` command.
    nlohmann::json state();

    /**
     * @brief Does what is asked, in the background.
     * @param wish One of {"check": true}, {"install": "1.2.0"}, {"skip": "1.2.0"}, {"automatic": bool}, {"prereleases": bool}.
     * @return The state, with "refused" and the reason if it can't be done.
     */
    nlohmann::json request(const nlohmann::json &wish);

    /// Does whatever is due. Called by one thread, again and again.
    void tick();

    /// Whether something was asked for that tick() hasn't done yet.
    bool has_work();

  private:
    void look();
    void install();
    void settle();
    void save();
    std::optional<release_t> offer();

    outside_t outside;
    std::mutex mutex;
    bool automatic = true;
    bool prereleases = false;
    std::string skipped;
    std::string came_from;
    std::int64_t looked = 0;
    std::int64_t quiet_until = 0;
    std::int64_t started = 0;
    std::optional<release_t> found;
    bool wants_look = false;
    std::string wants_install;
    std::string installing;
    int percent = 0;
    std::string trouble;
    std::string failure;
  };

  /// Starts looking. What it returns stops it.
  std::unique_ptr<platf::deinit_t> start();

  /// The state() and request() of the running one, as JSON.
  std::string state();
  std::string request(const std::string &wish);

  /// "Check for Updates" in the menu beside the clock: the answer is shown there too.
  void check_from_tray();
}  // namespace duoshine::update
