/**
 * @file src/duoshine_update.cpp
 * @brief Definitions for new versions of DuoShine.
 */
// standard includes
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <format>
#include <fstream>
#include <limits>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <thread>

// platform includes
#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <Windows.h>
  #include <shellapi.h>
#endif

// lib includes
#include <boost/process/v1.hpp>
#include <curl/curl.h>
#include <openssl/evp.h>

// local includes
#include "duoshine_signature.h"
#include "duoshine_update.h"
#include "logging.h"
#include "rtsp.h"
#include "system_tray.h"
#include "utility.h"

#ifdef _WIN32
  #include "platform/windows/misc.h"
  #include "platform/windows/utf_utils.h"
#endif

using namespace std::literals;
namespace fs = std::filesystem;
using nlohmann::json;

namespace duoshine::update {
  namespace {
    constexpr auto DAY = 86400;
    constexpr auto REPOSITORY = "DerekDefense/DuoShine";

    /// The parts of a number such as 1.2.0 or 1.2.0-beta.1. Sunshine's own begin with a year and aren't DuoShine's.
    /// The last part puts 1.2.0 after all of its prereleases.
    std::optional<std::array<int, 4>> parts(const std::string &version) {
      static const std::regex number {R"((\d{1,3})\.(\d{1,5})\.(\d{1,5})(?:-beta\.(\d{1,5}))?)"};
      std::smatch found;
      if (!std::regex_match(version, found, number)) {
        return std::nullopt;
      }
      return std::array {std::stoi(found[1]), std::stoi(found[2]), std::stoi(found[3]), found[4].matched ? std::stoi(found[4]) : std::numeric_limits<int>::max()};
    }

    json describe(const release_t &release) {
      return {{"version", release.version}, {"prerelease", release.prerelease}, {"notes", release.notes}, {"page", release.page}, {"file", release.file}, {"size", release.size}, {"sha256", release.sha256}};
    }

    release_t undescribe(const json &saved) {
      return {saved.at("version"), saved.at("prerelease"), saved.at("notes"), saved.at("page"), saved.at("file"), saved.at("size"), saved.at("sha256")};
    }
  }  // namespace

  bool is_newer(const std::string &a, const std::string &b) {
    auto mine = parts(a);
    return mine && (!parts(b) || *mine > *parts(b));
  }

  std::string summary(const std::string &text) {
    std::string all;
    std::istringstream lines {text};
    for (std::string line; std::getline(lines, line) && !line.starts_with("**") && !line.starts_with("```");) {
      if (line.ends_with('\r')) {
        line.pop_back();
      }
      all += line + '\n';
    }
    auto from = all.find_first_not_of(" \n");
    return from == std::string::npos ? "" : all.substr(from, all.find_last_not_of(" \n") + 1 - from);
  }

  bool may_visit(const std::string &address) {
    static const std::regex githubs {R"(https://(api\.github\.com|github\.com|objects\.githubusercontent\.com|release-assets\.githubusercontent\.com)/.*)", std::regex::icase};
    return std::regex_match(address, githubs);
  }

  std::optional<release_t> newest(const std::string &list, const std::string &have, bool prereleases, const std::string &name) {
    std::optional<release_t> best;
    for (auto &release : json::parse(list)) {
      auto tag = release.at("tag_name").get<std::string>();
      auto version = tag.starts_with('v') ? tag.substr(1) : "";
      auto early = release.at("prerelease").get<bool>() || version.contains('-');
      if (release.at("draft").get<bool>() || (early && !prereleases) || !is_newer(version, best ? best->version : have)) {
        continue;
      }
      release_t one {version, early, release.at("body").is_string() ? summary(release.at("body")) : "", "https://github.com/"s + REPOSITORY + "/releases/tag/" + tag};
      for (auto &asset : release.at("assets")) {
        if (asset.at("name") == name) {
          one.file = asset.at("browser_download_url");
          one.size = asset.at("size");
        }
      }
      if (name.empty() || !one.file.empty()) {
        best = one;
      }
    }
    return best;
  }

  updater_t::updater_t(outside_t from_outside):
      outside {std::move(from_outside)} {
    started = outside.now();
    try {
      std::ifstream file {outside.settings};
      if (!file) {
        return;
      }
      auto saved = json::parse(file);
      automatic = saved.value("automatic", true);
      prereleases = saved.value("prereleases", false);
      skipped = saved.value("skipped", "");
      looked = saved.value("looked", std::int64_t {0});
      if (auto from = saved.value("came_from", ""); !from.empty() && is_newer(outside.have, from)) {
        came_from = from;
      }
      if (saved.contains("found") && is_newer(saved["found"].at("version"), outside.have)) {
        found = undescribe(saved["found"]);
      }
    } catch (const std::exception &e) {
      BOOST_LOG(warning) << "DuoShine: the choices about updates couldn't be read: "sv << e.what();
    }
  }

  void updater_t::save() {
    json all {{"automatic", automatic}, {"prereleases", prereleases}, {"skipped", skipped}, {"looked", looked}, {"came_from", came_from}};
    if (found) {
      all["found"] = describe(*found);
    }
    auto beside = outside.settings;
    beside += ".new";
    std::error_code error;
    fs::create_directories(outside.settings.parent_path(), error);
    {
      std::ofstream file {beside};
      file << all.dump(2) << '\n';
    }
    fs::rename(beside, outside.settings, error);
    if (error) {
      BOOST_LOG(warning) << "DuoShine: the choices about updates couldn't be saved: "sv << error.message();
    }
  }

  std::optional<release_t> updater_t::offer() {
    return found && found->version != skipped ? found : std::nullopt;
  }

  void updater_t::settle() {
    if (auto failed = outside.failed(); !failed.empty()) {
      BOOST_LOG(warning) << "DuoShine: the update didn't work: "sv << failed;
      std::lock_guard lock {mutex};
      failure = failed;
      installing.clear();
    }
  }

  json updater_t::state() {
    bool streaming = outside.streaming();
    settle();
    std::lock_guard lock {mutex};
    json answer {
      {"version", outside.have},
      {"automatic", automatic},
      {"prereleases", prereleases},
      {"checking", wants_look},
      {"checked", looked},
      {"streaming", streaming},
      {"canInstall", !outside.name.empty()},
      {"available", nullptr},
    };
    if (found) {
      answer["available"] = {{"version", found->version}, {"prerelease", found->prerelease}, {"notes", found->notes}, {"page", found->page}, {"skipped", found->version == skipped}};
    }
    if (!trouble.empty()) {
      answer["trouble"] = trouble;
    }
    if (!came_from.empty()) {
      answer["cameFrom"] = came_from;
    }
    if (!installing.empty() || !wants_install.empty()) {
      answer["installing"] = {{"version", installing.empty() ? wants_install : installing}, {"percent", percent}};
    }
    if (!failure.empty()) {
      answer["failed"] = failure;
    }
    return answer;
  }

  json updater_t::request(const json &wish) {
    std::string refused;
    bool streaming = outside.streaming();
    {
      std::lock_guard lock {mutex};
      try {
        if (wish.value("check", false)) {
          wants_look = true;
          trouble.clear();
          failure.clear();
          skipped.clear();  // asked for, so it is shown again
          came_from.clear();
        }
        if (wish.contains("automatic")) {
          automatic = wish.at("automatic").get<bool>();
        }
        if (wish.contains("prereleases") && wish.at("prereleases").get<bool>() != prereleases) {
          prereleases = !prereleases;
          wants_look = true;
          if (found && found->prerelease && !prereleases) {
            found.reset();
          }
        }
        if (wish.contains("skip") && found && wish.at("skip") == found->version) {
          skipped = found->version;
        }
        if (wish.contains("seen")) {
          came_from.clear();
        }
        if (wish.contains("install")) {
          if (!found || wish.at("install") != found->version) {
            refused = "That version isn't on offer. Check for updates first.";
          } else if (outside.name.empty()) {
            refused = "This DuoShine can't update itself. Its release page has the new version.";
          } else if (streaming) {
            refused = "A device is streaming. Try again when it has stopped.";
          } else if (installing.empty()) {
            wants_install = found->version;
            percent = 0;
            failure.clear();
          }
        }
        save();
      } catch (const json::exception &) {
        refused = "Not understood.";
      }
    }
    auto answer = state();
    if (!refused.empty()) {
      answer["refused"] = refused;
    }
    return answer;
  }

  bool updater_t::has_work() {
    std::lock_guard lock {mutex};
    return wants_look || !wants_install.empty();
  }

  void updater_t::look() {
    bool with_prereleases;
    {
      std::lock_guard lock {mutex};
      with_prereleases = prereleases;
    }
    std::optional<release_t> best;
    std::string problem;
    try {
      best = newest(outside.list(), outside.have, with_prereleases, outside.name);
      if (best) {
        auto sums = outside.file(best->version, "checksums.txt");
        auto proof = outside.file(best->version, "checksums.txt.sig");
        auto files = sums && proof ? signature::read(*sums, *proof, outside.keys(), best->version) : std::nullopt;
        if (!files || (!outside.name.empty() && !files->contains(outside.name))) {
          throw std::runtime_error {"DuoShine " + best->version + " is on GitHub, but isn't signed by DuoShine's maker, so it isn't offered. Don't install it by hand either."};
        }
        best->sha256 = outside.name.empty() ? "" : files->at(outside.name);
      }
    } catch (const json::exception &) {
      problem = "GitHub's answer couldn't be read.";
    } catch (const std::exception &e) {
      problem = e.what();
    }
    std::lock_guard lock {mutex};
    wants_look = with_prereleases != prereleases;  // changed in the meantime, so once more
    trouble = problem;
    if (problem.empty()) {
      found = best;
      looked = outside.now();
      save();
      BOOST_LOG(info) << "DuoShine: "sv << (best ? "version " + best->version + " is available" : "there is no newer version"s);
    } else {
      quiet_until = outside.now() + 3600;
      BOOST_LOG(info) << "DuoShine: looking for a new version didn't work: "sv << problem;
    }
  }

  void updater_t::install() {
    release_t release;
    {
      std::lock_guard lock {mutex};
      installing = std::exchange(wants_install, "");
      if (!found || found->version != installing) {
        installing.clear();
        return;
      }
      release = *found;
      came_from = outside.have;  // the new version reads this when it starts
      save();
      came_from.clear();
    }
    try {
      BOOST_LOG(info) << "DuoShine: installing version "sv << release.version;
      outside.install(release, [this](int part) {
        std::lock_guard lock {mutex};
        percent = part;
      });
    } catch (const std::exception &e) {
      BOOST_LOG(warning) << "DuoShine: installing version "sv << release.version << " didn't work: "sv << e.what();
      std::lock_guard lock {mutex};
      failure = e.what();
      installing.clear();
      save();
    }
  }

  void updater_t::tick() {
    auto time = outside.now();
    bool streaming = outside.streaming();
    settle();
    bool look_now;
    {
      std::lock_guard lock {mutex};
      // Not in the first minute, when the PC may still be starting. After that once a day, also if the clock was put back.
      bool due = automatic && !streaming && time >= started + 60 && time >= quiet_until && (time >= looked + DAY || looked > time);
      look_now = wants_look || due;
    }
    if (look_now) {
      look();
    }
    bool install_now;
    std::optional<release_t> tell_now;
    {
      std::lock_guard lock {mutex};
      install_now = !wants_install.empty();
      if (automatic && installing.empty() && !install_now) {
        tell_now = offer();
      }
    }
    if (install_now) {
      install();
    } else if (tell_now && !streaming) {
      outside.tell(*tell_now);
    }
  }

  namespace {
    std::atomic<bool> stopping;
    std::mutex wake_mutex;
    std::condition_variable wake;
    std::shared_ptr<updater_t> running;  // guarded by wake_mutex

    std::shared_ptr<updater_t> current() {
      std::lock_guard lock {wake_mutex};
      return running;
    }

    struct not_there: std::runtime_error {
      using std::runtime_error::runtime_error;
    };

    /// Gets something from GitHub, encrypted all the way. Where GitHub sends one on to has to be GitHub's too.
    void fetch(const std::string &url, const std::function<bool(const char *, std::size_t)> &take, const std::function<void(int)> &progress = {}) {
      util::safe_ptr<CURL, curl_easy_cleanup> curl {curl_easy_init()};
      util::safe_ptr<curl_slist, curl_slist_free_all> headers {curl_slist_append(nullptr, "Accept: application/vnd.github+json, application/octet-stream")};
      if (!curl) {
        throw std::runtime_error {"The connection couldn't be prepared."};
      }
      curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "https");
      curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 0L);
      curl_easy_setopt(curl.get(), CURLOPT_SSLVERSION, (long) CURL_SSLVERSION_TLSv1_2);
      curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "DuoShine");
      curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
      curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
      curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 20L);
      curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
      curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 30L);
      // Only what is asked for is taken, and not the page that comes with an error or with being sent on
      std::pair to {curl.get(), &take};
      curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &to);
      curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, +[](char *data, std::size_t one, std::size_t count, void *where) -> std::size_t {
        auto &with = *static_cast<decltype(to) *>(where);
        long status = 0;
        curl_easy_getinfo(with.first, CURLINFO_RESPONSE_CODE, &status);
        return status != 200 || (*with.second)(data, one * count) ? one * count : 0;
      });
      curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
      curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &progress);
      curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, +[](void *to, curl_off_t all, curl_off_t part, curl_off_t, curl_off_t) -> int {
        if (auto &tell = *static_cast<const std::function<void(int)> *>(to); tell && all > 0) {
          tell((int) (part * 100 / all));
        }
        return stopping ? 1 : 0;
      });
      long status = 0;
      auto address = url;
      for (int visits = 0; visits < 6; ++visits) {
        if (!may_visit(address)) {
          throw std::runtime_error {"GitHub sent DuoShine on to an address that isn't GitHub's. Nothing was changed."};
        }
        curl_easy_setopt(curl.get(), CURLOPT_URL, address.c_str());
        if (auto result = curl_easy_perform(curl.get()); result != CURLE_OK) {
          BOOST_LOG(info) << "DuoShine: "sv << curl_easy_strerror(result);
          throw std::runtime_error {"GitHub can't be reached. Is this PC connected to the internet?"};
        }
        curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
        const char *next = nullptr;
        curl_easy_getinfo(curl.get(), CURLINFO_REDIRECT_URL, &next);
        if (!next) {
          break;
        }
        address = next;
      }
      if (status == 403 || status == 429) {
        throw std::runtime_error {"GitHub asks to wait. It allows 60 questions an hour from one network."};
      }
      if (status == 404) {
        throw not_there {"GitHub doesn't have that file."};
      }
      if (status != 200) {
        throw std::runtime_error {"GitHub answered with " + std::to_string(status) + '.'};
      }
    }

    std::string list() {
      std::string answer;
      fetch("https://api.github.com/repos/"s + REPOSITORY + "/releases?per_page=30", [&answer](const char *data, std::size_t size) {
        answer.append(data, size);
        return answer.size() < 8'000'000;
      });
      return answer;
    }

    std::optional<std::string> small_file(const std::string &version, const std::string &name) {
      std::string answer;
      try {
        fetch("https://github.com/"s + REPOSITORY + "/releases/download/v" + version + '/' + name, [&answer](const char *data, std::size_t size) {
          answer.append(data, size);
          return answer.size() < 100'000;
        });
      } catch (const not_there &) {
        return std::nullopt;
      }
      return answer;
    }

    std::string keys_here() {
      std::ifstream file {SUNSHINE_ASSETS_DIR "/release-key.pub"};
      return {std::istreambuf_iterator<char> {file}, {}};
    }

#ifdef _WIN32
    /// Fetches a release's file, and keeps it only if it is, to the last bit, the one that was signed.
    void fetch_file(const release_t &release, const fs::path &to, const std::function<void(int)> &progress) {
      if (release.sha256.size() != 64) {
        throw std::runtime_error {"This version can't be checked. Nothing was changed."};
      }
      fs::create_directories(to.parent_path());
      util::safe_ptr<EVP_MD_CTX, EVP_MD_CTX_free> sum {EVP_MD_CTX_new()};
      EVP_DigestInit_ex(sum.get(), EVP_sha256(), nullptr);
      std::int64_t arrived = 0;
      {
        std::ofstream file {to, std::ios::binary | std::ios::trunc};
        fetch(
          release.file,
          [&](const char *data, std::size_t size) {
            arrived += (std::int64_t) size;
            return EVP_DigestUpdate(sum.get(), data, size) == 1 && file.write(data, (std::streamsize) size) && arrived <= release.size;
          },
          progress
        );
      }
      std::array<std::uint8_t, 32> digest {};
      EVP_DigestFinal_ex(sum.get(), digest.data(), nullptr);
      std::string hex;
      for (auto byte : digest) {
        hex += std::format("{:02x}", byte);
      }
      if (arrived != release.size || hex != release.sha256) {
        std::error_code ignored;
        fs::remove(to, ignored);
        throw std::runtime_error {"What was downloaded isn't DuoShine " + release.version + " as it was released. Nothing was changed."};
      }
    }

    void close_handle(void *handle) {
      CloseHandle(handle);
    }

    util::safe_ptr<void, close_handle> installer;

    /// The folder is DuoShine's own, in Program Files, where only administrators can change a file between the check and the start.
    fs::path download_folder() {
      return platf::appdata() / "update";
    }

    void install_here(const release_t &release, const std::function<void(int)> &progress) {
      auto file = download_folder() / "duoshine-windows-installer.exe";
      fetch_file(release, file, progress);
      auto command = L'"' + file.wstring() + L"\" /S";
      if (platf::is_running_as_system()) {
        // DuoShine's service may install programs, so Windows needn't ask. The installer has to outlive it.
        STARTUPINFOW how {sizeof(how)};
        PROCESS_INFORMATION started {};
        if (!CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_BREAKAWAY_FROM_JOB | CREATE_NO_WINDOW, nullptr, nullptr, &how, &started)) {
          throw std::runtime_error {"Windows didn't start the installer. Its error is " + std::to_string(GetLastError()) + '.'};
        }
        CloseHandle(started.hThread);
        installer.reset(started.hProcess);
        return;
      }
      SHELLEXECUTEINFOW how {sizeof(how)};
      how.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
      how.lpVerb = L"runas";
      how.lpFile = file.c_str();
      how.lpParameters = L"/S";
      if (!ShellExecuteExW(&how)) {
        throw std::runtime_error {GetLastError() == ERROR_CANCELLED ? "Windows wasn't given permission. Nothing was changed." : "Windows didn't start the installer."};
      }
      installer.reset(how.hProcess);
    }

    /// The installer ends DuoShine before it is done. If it is done and this is still here, something is wrong.
    std::string failed_here() {
      DWORD code;
      if (!installer || !GetExitCodeProcess(installer.get(), &code) || code == STILL_ACTIVE) {
        return "";
      }
      installer.reset();
      return "The installer ended with " + std::to_string(code) + ", and DuoShine is still the old one.";
    }

    /// Whether this version hasn't been told about yet since DuoShine started.
    bool first_time(const std::string &version) {
      static std::mutex mutex;
      static std::string told;
      std::lock_guard lock {mutex};
      return std::exchange(told, version) != version;
    }

    void ask(const release_t &release) {
      std::thread {[release] {
        auto text = "Install DuoShine " + release.version + " now?\n\n" + (release.notes.empty() ? "" : release.notes + "\n\n") + "DuoShine restarts. Your settings and paired devices stay.";
        if (MessageBoxW(nullptr, utf_utils::from_utf8(text).c_str(), L"DuoShine", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) == IDYES) {
          auto answer = json::parse(request(json {{"install", release.version}}.dump()));
          if (answer.contains("refused")) {
            system_tray::update_tray_message("DuoShine wasn't updated", answer["refused"]);
          }
        }
      }}.detach();
    }

    void tell_here(const release_t &release) {
      static release_t offered;
      if (!first_time(release.version)) {
        return;
      }
      offered = release;
      system_tray::update_tray_message("DuoShine " + release.version + " is available", "Click here to install it.", [] {
        ask(offered);
      });
    }

    /// After an update, the new version says that it is there. The icon beside the clock needs a moment before it can.
    void tell_what_was_done(updater_t &updater) {
      auto now = updater.state();
      for (int i = 0; now.contains("cameFrom") && i < 30 && !stopping; i++) {
        std::this_thread::sleep_for(1s);
      }
      if (now.contains("cameFrom") && !stopping) {
        system_tray::update_tray_message("DuoShine is now " + now.value("version", ""s), "Your settings and paired devices are as they were.");
        updater.request({{"seen", true}});
      }
    }

    constexpr auto FILE_HERE = "duoshine-windows-installer.exe";
#elif defined(__linux__)
    /// The `duoshine` command beside this program. Only the package for SteamOS has it.
    fs::path command() {
      std::error_code error;
      auto one = fs::read_symlink("/proc/self/exe", error).parent_path() / "duoshine";
      return !error && fs::exists(one, error) ? one : fs::path {};
    }

    /// The first line of a file that the command wrote.
    std::string line_in(const char *name) {
      std::ifstream file {platf::appdata() / name};
      std::string line;
      std::getline(file, line);
      return line;
    }

    /// Runs `duoshine update WORD VERSION` in a unit of its own, because it ends this one. The libraries DuoShine brings aren't for others.
    void run(const std::string &word, const std::string &version) {
      namespace bp = boost::process::v1;
      auto environment = boost::this_process::environment();
      bp::environment own = environment;
      own.erase("LD_LIBRARY_PATH");
      std::error_code error;
      auto code = bp::system(bp::search_path("systemd-run"), "--user", "--collect", "--quiet", "--unit=duoshine-update-" + word, command().string(), "update", word, version, own, bp::std_out > bp::null, bp::std_err > bp::null, bp::std_in < bp::null, error);
      if (word == "run" && (error || code != 0)) {
        throw std::runtime_error {"The update couldn't be started. In Konsole: duoshine update"};
      }
    }

    void install_here(const release_t &release, const std::function<void(int)> &) {
      run("run", release.version);
    }

    std::string failed_here() {
      auto line = line_in("update-failed");
      if (!line.empty()) {
        std::error_code ignored;
        fs::remove(platf::appdata() / "update-failed", ignored);
      }
      return line;
    }

    /// In Desktop Mode this shows a notification, once for each version. In Gaming Mode the panel does.
    void tell_here(const release_t &release) {
      static std::int64_t last = 0;
      if (auto now = std::time(nullptr); now >= last + 1200) {
        last = now;
        if (line_in("update-told") != release.version) {
          run("tell", release.version);
        }
      }
    }

    const char *const FILE_HERE = "duoshine-steamos.tar.gz";
#else
    void install_here(const release_t &, const std::function<void(int)> &) {}

    std::string failed_here() {
      return "";
    }

    void tell_here(const release_t &) {}

    constexpr auto FILE_HERE = "";
#endif

#ifndef _WIN32
    void tell_what_was_done(updater_t &) {}  // the panel and the notification of the update itself do
#endif

    class thread_t: public platf::deinit_t {
    public:
      thread_t() {
        stopping = false;
        worker = std::thread {[] {
          platf::set_thread_name("duoshine::update");
          auto updater = current();
          tell_what_was_done(*updater);
          while (!stopping) {
            updater->tick();
            std::unique_lock lock {wake_mutex};
            wake.wait_for(lock, 30s, [&updater] {
              return stopping || updater->has_work();
            });
          }
        }};
      }

      ~thread_t() override {
        {
          std::lock_guard lock {wake_mutex};
          stopping = true;
        }
        wake.notify_all();
        worker.join();
        std::lock_guard lock {wake_mutex};
        running.reset();
      }

    private:
      std::thread worker;
    };
  }  // namespace

  std::unique_ptr<platf::deinit_t> start() {
    std::string name = FILE_HERE;
#ifdef __linux__
    if (command().empty()) {
      name.clear();
    }
#elif defined(_WIN32)
    std::error_code ignored;
    fs::remove_all(download_folder(), ignored);
#endif
    {
      std::lock_guard lock {wake_mutex};
      running = std::make_shared<updater_t>(outside_t {
        platf::appdata() / "updates.json",
        PROJECT_VERSION,
        name,
        [] {
          return (std::int64_t) std::time(nullptr);
        },
        [] {
          return rtsp_stream::session_count() > 0;
        },
        list,
        small_file,
        keys_here,
        tell_here,
        install_here,
        failed_here,
      });
    }
    return std::make_unique<thread_t>();
  }

  std::string state() {
    auto updater = current();
    return updater ? updater->state().dump() : "{}";
  }

  std::string request(const std::string &wish) {
    auto updater = current();
    auto read = json::parse(wish, nullptr, false);
    if (!updater || !read.is_object()) {
      return R"({"refused": "Not understood."})";
    }
    auto answer = updater->request(read).dump();
    wake.notify_all();
    return answer;
  }

  void check_from_tray() {
#ifdef _WIN32
    std::thread {[] {
      request(R"({"check": true})");
      json now;
      do {
        std::this_thread::sleep_for(300ms);
        now = json::parse(state());
      } while (now.value("checking", false));
      if (now.contains("trouble")) {
        system_tray::update_tray_message("No answer about updates", now["trouble"]);
      } else if (!now.contains("available") || now["available"].is_null()) {
        system_tray::update_tray_message("DuoShine is up to date", "You have " + now.value("version", ""s) + ", the newest version.");
      } else {
        auto &one = now["available"];
        first_time(one["version"]);
        ask({one["version"], one["prerelease"], one["notes"]});
      }
    }}.detach();
#endif
  }
}  // namespace duoshine::update
