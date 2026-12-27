/**
 * @file tests/unit/test_duoshine_update.cpp
 * @brief Test src/duoshine_update.* and src/duoshine_signature.*
 */
#include "../tests_common.h"
#include "duoshine_signed_lists.h"

#include <fstream>
#include <src/duoshine_signature.h>
#include <src/duoshine_update.h>

using namespace duoshine::update;
using signed_lists::KEY;
using signed_lists::LISTS;
using signed_lists::OTHER_KEY;
using nlohmann::json;

namespace {
  constexpr auto FILE_NAME = "duoshine-steamos.tar.gz";

  json published(const std::string &version, bool prerelease = false, const std::string &name = FILE_NAME) {
    return {
      {"tag_name", "v" + version},
      {"draft", false},
      {"prerelease", prerelease},
      {"body", "What " + version + " brings.\r\n\r\n- One thing\r\n\r\n**SteamOS**, in Konsole:\r\n\r\n```\r\ncurl\r\n```"},
      {"assets", {{{"name", name}, {"browser_download_url", "https://github.com/" + version}, {"size", 5}, {"digest", "sha256:" + std::string(64, 'a')}}}},
    };
  }

  struct DuoShineUpdateTest: testing::Test {
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "duoshine-update-test";
    std::int64_t time = 1'000'000'000;
    bool streaming = false;
    json list = json::array({published("1.1.0"), published("1.0.2")});
    std::string no_answer;
    std::string unsigned_version;
    std::string keys = KEY;
    std::string failed;
    int looks = 0;
    std::vector<std::string> told;
    std::vector<std::string> installed;

    void SetUp() override {
      std::filesystem::remove_all(folder);
    }

    void TearDown() override {
      std::filesystem::remove_all(folder);
    }

    updater_t make(const std::string &have = "1.0.2") {
      return updater_t {outside_t {
        folder / "updates.json",
        have,
        FILE_NAME,
        [this] {
          return time;
        },
        [this] {
          return streaming;
        },
        [this] {
          looks++;
          if (!no_answer.empty()) {
            throw std::runtime_error {no_answer};
          }
          return list.dump();
        },
        [this](const std::string &version, const std::string &name) -> std::optional<std::string> {
          if (version != unsigned_version && name == "checksums.txt") {
            return LISTS.at(version).first;
          }
          return version == unsigned_version ? std::nullopt : std::optional {LISTS.at(version).second};
        },
        [this] {
          return keys;
        },
        [this](const release_t &release) {
          told.push_back(release.version);
        },
        [this](const release_t &release, const std::function<void(int)> &) {
          installed.push_back(release.version);
        },
        [this] {
          return failed;
        },
      }};
    }
  };
}  // namespace

TEST(DuoShineVersionTest, ComparesNumbersAndNotWords) {
  EXPECT_TRUE(is_newer("1.10.0", "1.9.9"));
  EXPECT_FALSE(is_newer("1.0.2", "1.0.2"));
  EXPECT_FALSE(is_newer("1.0.1", "1.0.2"));
  EXPECT_TRUE(is_newer("1.0.2", "test-3f2a1b9"));  // a test build has no number
  EXPECT_FALSE(is_newer("2026.516.143833", "1.0.2"));  // that is Sunshine's
  EXPECT_FALSE(is_newer("1.1", "1.0.2"));
}

TEST(DuoShineVersionTest, PrereleasesComeBeforeTheirRelease) {
  EXPECT_TRUE(is_newer("1.4.0-beta.1", "1.3.9"));
  EXPECT_TRUE(is_newer("1.4.0-beta.10", "1.4.0-beta.9"));
  EXPECT_TRUE(is_newer("1.4.0", "1.4.0-beta.10"));
  EXPECT_FALSE(is_newer("1.4.0-beta.1", "1.4.0"));
  EXPECT_FALSE(is_newer("1.4.0-beta.1", "1.4.0-beta.1"));
  EXPECT_FALSE(is_newer("1.4.0-rc1", "1.3.9"));
  // The name alone is enough, also if someone forgot to mark it as one.
  auto list = json::array({published("1.4.0-beta.2"), published("1.4.0-beta.1", true), published("1.3.2")}).dump();
  EXPECT_EQ(newest(list, "1.3.1", false, FILE_NAME)->version, "1.3.2");
  EXPECT_EQ(newest(list, "1.3.1", true, FILE_NAME)->version, "1.4.0-beta.2");
  EXPECT_TRUE(newest(list, "1.3.1", true, FILE_NAME)->prerelease);
  EXPECT_FALSE(newest(list, "1.4.0", true, FILE_NAME));
}

TEST(DuoShineVersionTest, VisitsOnlyGitHub) {
  EXPECT_TRUE(may_visit("https://api.github.com/repos/DerekDefense/DuoShine/releases?per_page=30"));
  EXPECT_TRUE(may_visit("https://github.com/DerekDefense/DuoShine/releases/download/v1.1.0/duoshine-windows-installer.exe"));
  EXPECT_TRUE(may_visit("https://release-assets.githubusercontent.com/a/file?with=words"));
  EXPECT_FALSE(may_visit("http://github.com/DerekDefense/DuoShine"));
  EXPECT_FALSE(may_visit("https://example.com/duoshine-windows-installer.exe"));
  EXPECT_FALSE(may_visit("https://github.com.example.com/"));
  EXPECT_FALSE(may_visit("https://github.com:444/"));
}

TEST(DuoShineSignatureTest, TakesOnlyWhatItsMakerSigned) {
  using duoshine::signature::read;
  const auto &[list, proof] = LISTS.at("1.2.0");
  auto files = read(list, proof, KEY, "1.2.0");
  ASSERT_TRUE(files);
  EXPECT_EQ(files->at(FILE_NAME), std::string(64, 'a'));
  EXPECT_EQ(files->size(), 2);
  EXPECT_TRUE(read(list, proof, "# two of them, while one follows the other\n" + OTHER_KEY + KEY, "1.2.0"));

  EXPECT_FALSE(read(list, proof, OTHER_KEY, "1.2.0"));
  EXPECT_FALSE(read(list, proof, "", "1.2.0"));
  EXPECT_FALSE(read(list, proof, KEY, "1.3.0"));
  EXPECT_FALSE(read(list + "\n", proof, KEY, "1.2.0"));
  EXPECT_FALSE(read(list, LISTS.at("1.3.0").second, KEY, "1.2.0"));
  EXPECT_FALSE(read(list, "", KEY, "1.2.0"));
  EXPECT_FALSE(read(list, proof.substr(0, proof.size() / 2), KEY, "1.2.0"));
  EXPECT_FALSE(read(LISTS.at("for something else").first, LISTS.at("for something else").second, KEY, "1.2.0"));
  EXPECT_FALSE(read(LISTS.at("of another app").first, LISTS.at("of another app").second, KEY, "1.2.0"));
  EXPECT_FALSE(read(LISTS.at("of another owner").first, LISTS.at("of another owner").second, KEY, "1.2.0"));
}

TEST(DuoShineVersionTest, KeepsWhatChangedAndLeavesOutHowToInstall) {
  EXPECT_EQ(published("1.1.0")["body"].get<std::string>().find("Konsole") != std::string::npos, true);
  EXPECT_EQ(summary(published("1.1.0")["body"]), "What 1.1.0 brings.\n\n- One thing");
  EXPECT_EQ(summary(""), "");
}

TEST(DuoShineVersionTest, ChoosesTheNewestThatCounts) {
  json list {published("1.2.0", true), published("1.0.3"), published("1.1.0"), published("1.3.0", false, "something-else.zip"), published("2026.516.143833")};
  list.push_back(published("1.4.0"));
  list.back()["draft"] = true;
  EXPECT_EQ(newest(list.dump(), "1.0.2", false, FILE_NAME)->version, "1.1.0");
  EXPECT_EQ(newest(list.dump(), "1.0.2", true, FILE_NAME)->version, "1.2.0");
  EXPECT_FALSE(newest(list.dump(), "1.1.0", false, FILE_NAME));
  auto one = *newest(list.dump(), "1.0.2", false, FILE_NAME);
  EXPECT_EQ(one.size, 5);
  EXPECT_EQ(one.page, "https://github.com/DerekDefense/DuoShine/releases/tag/v1.1.0");
  EXPECT_ANY_THROW(newest("<html>", "1.0.2", false, FILE_NAME));
  EXPECT_ANY_THROW(newest(R"({"message": "no"})", "1.0.2", false, FILE_NAME));
}

TEST_F(DuoShineUpdateTest, LooksOnceADayAndTellsButInstallsNothing) {
  auto updater = make();
  updater.tick();
  EXPECT_EQ(looks, 0);  // not in the first minute
  time += 61;
  updater.tick();
  updater.tick();
  EXPECT_EQ(looks, 1);
  EXPECT_EQ(told.back(), "1.1.0");
  EXPECT_TRUE(installed.empty());
  EXPECT_EQ(updater.state()["available"]["version"], "1.1.0");
  time += 86400;
  updater.tick();
  EXPECT_EQ(looks, 2);

  auto again = make();  // a restart remembers when it last looked, and what it found
  time += 61;
  again.tick();
  EXPECT_EQ(looks, 2);
  EXPECT_EQ(again.state()["available"]["version"], "1.1.0");
}

TEST_F(DuoShineUpdateTest, TellsNothingDuringAStreamAndInstallsNothingEither) {
  auto updater = make();
  streaming = true;
  time += 61;
  updater.tick();
  EXPECT_EQ(looks, 0);  // the daily look waits too, but a button doesn't
  updater.request({{"check", true}});
  updater.tick();
  EXPECT_EQ(looks, 1);
  EXPECT_TRUE(told.empty());
  EXPECT_TRUE(updater.request({{"install", "1.1.0"}}).contains("refused"));
  updater.tick();
  EXPECT_TRUE(installed.empty());
  streaming = false;
  updater.tick();
  EXPECT_EQ(told.size(), 1);
}

TEST_F(DuoShineUpdateTest, InstallsAfterAYesAndOnlyWhatIsOnOffer) {
  auto updater = make();
  updater.request({{"check", true}});
  EXPECT_TRUE(updater.has_work());
  EXPECT_TRUE(updater.state()["checking"]);
  updater.tick();
  EXPECT_FALSE(updater.has_work());
  EXPECT_TRUE(updater.request({{"install", "9.9.9"}}).contains("refused"));
  EXPECT_FALSE(updater.request({{"install", "1.1.0"}}).contains("refused"));
  updater.tick();
  updater.tick();
  EXPECT_EQ(installed, std::vector<std::string> {"1.1.0"});
  EXPECT_EQ(updater.state()["installing"]["version"], "1.1.0");

  EXPECT_EQ(make("1.1.0").state()["cameFrom"], "1.0.2");  // the new version, when it starts
  EXPECT_TRUE(make("1.1.0").state()["available"].is_null());
  EXPECT_FALSE(make("1.0.2").state().contains("cameFrom"));

  failed = "The new one doesn't start.";
  auto state = updater.state();
  EXPECT_EQ(state["failed"], failed);
  EXPECT_FALSE(state.contains("installing"));
}

TEST_F(DuoShineUpdateTest, OffersNothingThatIsNotSigned) {
  unsigned_version = "1.1.0";
  auto updater = make();
  updater.request({{"check", true}});
  updater.tick();
  auto state = updater.state();
  EXPECT_TRUE(state["available"].is_null());
  EXPECT_NE(state["trouble"].get<std::string>().find("1.1.0 is on GitHub, but isn't signed"), std::string::npos);
  EXPECT_TRUE(updater.request({{"install", "1.1.0"}}).contains("refused"));
  updater.tick();
  EXPECT_TRUE(told.empty() && installed.empty());

  unsigned_version.clear();
  updater.request({{"check", true}});
  updater.tick();
  EXPECT_EQ(updater.state()["available"]["version"], "1.1.0");
}

TEST_F(DuoShineUpdateTest, ASkippedVersionStaysQuietUntilTheNextOneOrUntilAsked) {
  auto updater = make();
  updater.request({{"check", true}});
  updater.request({{"automatic", true}});
  updater.tick();
  told.clear();
  updater.request({{"skip", "1.1.0"}});
  updater.tick();
  EXPECT_TRUE(told.empty());
  EXPECT_TRUE(updater.state()["available"]["skipped"]);
  list.push_back(published("1.1.1"));
  time += 86400;
  updater.tick();
  EXPECT_EQ(told.back(), "1.1.1");
  updater.request({{"skip", "1.1.1"}});
  updater.request({{"check", true}});
  updater.tick();
  EXPECT_FALSE(updater.state()["available"]["skipped"]);
}

TEST_F(DuoShineUpdateTest, TheDailyLookCanBeTurnedOffAndTheButtonStillWorks) {
  auto updater = make();
  updater.request({{"automatic", false}});
  time += 10 * 86400;
  updater.tick();
  EXPECT_EQ(looks, 0);
  EXPECT_FALSE(make().state()["automatic"]);
  updater.request({{"check", true}});
  updater.tick();
  EXPECT_EQ(updater.state()["available"]["version"], "1.1.0");
  EXPECT_TRUE(told.empty());
}

TEST_F(DuoShineUpdateTest, PrereleasesAreAChoice) {
  list.push_back(published("1.2.0", true));
  auto updater = make();
  updater.request({{"check", true}});
  updater.tick();
  EXPECT_EQ(updater.state()["available"]["version"], "1.1.0");
  updater.request({{"prereleases", true}});
  updater.tick();
  EXPECT_EQ(updater.state()["available"]["version"], "1.2.0");
  EXPECT_TRUE(updater.state()["available"]["prerelease"]);
  updater.request({{"prereleases", false}});
  updater.tick();
  EXPECT_EQ(updater.state()["available"]["version"], "1.1.0");
}

TEST_F(DuoShineUpdateTest, SaysWhyWhenGitHubGivesNoAnswer) {
  no_answer = "GitHub can't be reached.";
  auto updater = make();
  time += 61;
  updater.tick();
  updater.tick();
  EXPECT_EQ(looks, 1);  // and then rests for an hour
  EXPECT_EQ(updater.state()["trouble"], no_answer);
  no_answer.clear();
  updater.request({{"check", true}});
  updater.tick();
  EXPECT_FALSE(updater.state().contains("trouble"));
  list = "nonsense";
  updater.request({{"check", true}});
  updater.tick();
  EXPECT_EQ(updater.state()["trouble"], "GitHub's answer couldn't be read.");
  EXPECT_TRUE(updater.request({{"automatic", "maybe"}}).contains("refused"));
}

TEST_F(DuoShineUpdateTest, UnreadableChoicesAreReplaced) {
  std::filesystem::create_directories(folder);
  std::ofstream {folder / "updates.json"} << "{\"found\": 3";
  auto updater = make();
  EXPECT_TRUE(updater.state()["automatic"]);
  updater.request({{"prereleases", true}});
  EXPECT_TRUE(make().state()["prereleases"]);
}
