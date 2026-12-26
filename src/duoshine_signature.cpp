/**
 * @file src/duoshine_signature.cpp
 * @brief Whether a release is signed by its maker, with a key that isn't on GitHub.
 */
// standard includes
#include <array>
#include <cstdint>
#include <regex>
#include <sstream>
#include <string_view>

// lib includes
#include <openssl/evp.h>

// local includes
#include "duoshine_signature.h"
#include "utility.h"

using namespace std::literals;

namespace duoshine::signature {
  namespace {
    constexpr auto KIND = "ssh-ed25519"sv;
    constexpr auto USE = "duo-release"sv;  // so that a signature made for anything else doesn't count
    constexpr auto MAGIC = "SSHSIG"sv;

    std::string decode(std::string_view text) {
      std::string letters;
      for (char c : text) {
        if (!std::isspace((unsigned char) c)) {
          letters += c;
        }
      }
      std::string data(letters.size() / 4 * 3, '\0');
      if (letters.empty() || letters.size() % 4 || EVP_DecodeBlock((unsigned char *) data.data(), (const unsigned char *) letters.data(), (int) letters.size()) != (int) data.size()) {
        return "";
      }
      data.resize(data.size() - (letters.ends_with("==") ? 2 : letters.ends_with('=') ? 1 : 0));
      return data;
    }

    /// SSH writes the length before everything, as four bytes.
    struct parts_t {
      std::string_view rest;
      bool fine = true;

      std::string_view take(std::size_t size) {
        if (size > rest.size()) {
          fine = false;
          return {};
        }
        auto part = rest.substr(0, size);
        rest.remove_prefix(size);
        return part;
      }

      std::uint32_t number() {
        std::uint32_t value = 0;
        for (char c : take(4)) {
          value = value << 8 | (unsigned char) c;
        }
        return value;
      }

      std::string_view next() {
        return take(number());
      }

      bool done() const {
        return fine && rest.empty();
      }
    };

    std::string with_length(std::string_view part) {
      std::string all;
      for (int shift = 24; shift >= 0; shift -= 8) {
        all += (char) (part.size() >> shift & 0xFF);
      }
      return all += part;
    }

    /// The format is OpenSSH's own, described in its PROTOCOL.sshsig.
    bool is_signed(const std::string &text, const std::string &signature, const std::string &keys) {
      constexpr auto BEGIN = "-----BEGIN SSH SIGNATURE-----"sv;
      auto begin = signature.find(BEGIN);
      auto end = signature.find("-----END SSH SIGNATURE-----");
      if (begin != 0 || end == std::string::npos) {
        return false;
      }
      auto data = decode(std::string_view {signature}.substr(BEGIN.size(), end - BEGIN.size()));
      parts_t all {data};
      bool known = all.take(MAGIC.size()) == MAGIC;
      known = all.number() == 1 && known;
      auto key = all.next();
      auto use = all.next();
      auto reserved = all.next();
      auto digest_name = all.next();
      parts_t value {all.next()};
      if (!known || !all.done() || use != USE || (digest_name != "sha512" && digest_name != "sha256")) {
        return false;
      }

      bool ours = false;
      std::istringstream lines {keys};
      for (std::string line; std::getline(lines, line);) {
        std::istringstream words {line};
        std::string kind, letters;
        ours = ours || (words >> kind >> letters && kind == KIND && decode(letters) == key);
      }
      parts_t half {key};
      bool right_kinds = half.next() == KIND && value.next() == KIND;
      auto point = half.next();
      auto proof = value.next();
      if (!ours || !right_kinds || !half.done() || !value.done() || point.size() != 32 || proof.size() != 64) {
        return false;
      }

      std::array<unsigned char, EVP_MAX_MD_SIZE> digest {};
      unsigned int size = 0;
      if (EVP_Digest(text.data(), text.size(), digest.data(), &size, digest_name == "sha512" ? EVP_sha512() : EVP_sha256(), nullptr) != 1) {
        return false;
      }
      auto what = std::string {MAGIC} + with_length(use) + with_length(reserved) + with_length(digest_name) + with_length({(const char *) digest.data(), size});
      util::safe_ptr<EVP_PKEY, EVP_PKEY_free> pkey {EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, (const unsigned char *) point.data(), point.size())};
      util::safe_ptr<EVP_MD_CTX, EVP_MD_CTX_free> check {EVP_MD_CTX_new()};
      return pkey && check && EVP_DigestVerifyInit(check.get(), nullptr, nullptr, nullptr, pkey.get()) == 1 &&
             EVP_DigestVerify(check.get(), (const unsigned char *) proof.data(), proof.size(), (const unsigned char *) what.data(), what.size()) == 1;
    }
  }  // namespace

  std::optional<std::map<std::string, std::string>> read(const std::string &list, const std::string &signature, const std::string &keys, const std::string &version) {
    std::istringstream lines {list};
    std::string line;
    if (!is_signed(list, signature, keys) || !std::getline(lines, line) || line != "# DerekDefense/DuoShine " + version) {
      return std::nullopt;
    }
    std::map<std::string, std::string> sums;
    static const std::regex one {"([0-9a-f]{64})  (\\S+)"};
    while (std::getline(lines, line)) {
      std::smatch found;
      if (line.empty() || line.starts_with('#')) {
        continue;
      }
      if (!std::regex_match(line, found, one) || !sums.emplace(found[2], found[1]).second) {
        return std::nullopt;
      }
    }
    return sums;
  }
}  // namespace duoshine::signature
