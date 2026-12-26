/**
 * @file src/duoshine_signature.h
 * @brief Whether a release is signed by its maker, with a key that isn't on GitHub.
 *
 * A release has a list of its files with their checksums, `checksums.txt`, and beside it `checksums.txt.sig`, which `ssh-keygen -Y sign`
 * made on the maker's own computer. So someone who gets into the GitHub account can publish something there, but nothing that is installed.
 */
#pragma once

// standard includes
#include <map>
#include <optional>
#include <string>

namespace duoshine::signature {
  /**
   * @brief Reads a signed list.
   * @param list The text of `checksums.txt`.
   * @param signature The text of `checksums.txt.sig`.
   * @param keys Public keys, one to a line, as in `release-key.pub`. A signature by any of them counts. Other lines are passed over.
   * @param version The version it has to be about.
   * @return The checksums by file name, or nothing if the signature isn't right or the list is about something else.
   */
  std::optional<std::map<std::string, std::string>> read(const std::string &list, const std::string &signature, const std::string &keys, const std::string &version);
}  // namespace duoshine::signature
