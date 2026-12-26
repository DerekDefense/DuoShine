/**
 * @file tests/unit/duoshine_signed_lists.h
 * @brief Lists of a release's files, signed by the real `ssh-keygen` with a key that was thrown away right after.
 */
#pragma once

#include <map>
#include <string>
#include <utility>

namespace signed_lists {
  const std::string KEY = R"(ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAII4w0ykXy841i3/qwxzSQwiY5C5+aruUuBijKljYQ4TL thrown away
)";
  const std::string OTHER_KEY = R"(ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIFu8uzfc/+/PJPh5mytpfhnYmH7iCvDGxSNPMm4KU0mP thrown away
)";

  const std::map<std::string, std::pair<std::string, std::string>> LISTS {
    {"1.0.3", {R"(# DuoShine 1.0.3
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAF1YJi5fr7Sz+sIC8Gc1c975n8BiDUICQoBk7T7YE3kJdeuswWIjIDm
pcHExYF4eDhKU6aBYp4wR/ZpmdoDbIAA==
-----END SSH SIGNATURE-----
)"}},
    {"1.1.0", {R"(# DuoShine 1.1.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABANeAAw/ycgD8SLCu3OOPpZ9jRMTnasKA3hhu850OtlvgZQ2QsKOtESo
rBm8wCJdza9KmA5u23kf4Neoe9hBDBAg==
-----END SSH SIGNATURE-----
)"}},
    {"1.1.1", {R"(# DuoShine 1.1.1
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABA5xYruIO/MvD2GFRZ5D9j385mgTu2pNaPzeOpNuWqw3Bee5kgZEwvIf
MxVKCbT7+AezaVGWIByV+efcX1dojfBA==
-----END SSH SIGNATURE-----
)"}},
    {"1.2.0", {R"(# DuoShine 1.2.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAHlOP70PQHkKEA4ahw28COR2Ih39pkOR1Piowrlwd4ZKtPxDOTwxfe3
eh6rejrgqcuL9CVn8+bg8yVUTuT16uAQ==
-----END SSH SIGNATURE-----
)"}},
    {"1.3.0", {R"(# DuoShine 1.3.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAz6SZNTHqu9JAT03akIEeyyEnM+JVwNRuFbG8xVkl5DHpZ06OxENXcY
aXNhukJ31DckQ/nPQqsfgQiQnTeMjaDw==
-----END SSH SIGNATURE-----
)"}},
    {"1.4.0", {R"(# DuoShine 1.4.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAebPiBaNUS81yXzpdD/LJc1zH019+rEfVMrAWWWp2RU4a78XeuaQ8ib
wUTvVAy7niSmPUT42Rzwf7KJ6cuRGpAw==
-----END SSH SIGNATURE-----
)"}},
    {"for something else", {R"(# DuoShine 1.2.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAAEZmlsZQAAAAAAAAAGc2hhNTEyAAAAUwAAAAtzc2gtZWQyNTUx
OQAAAEBN3fCT8keVIn/K0ANOTEAH7Pa9xQNO4SHnpC9q2ZU/xzC4xBoiAM2MUsuFPF9KIh
Fx4d+dyzPbl6JQciiRGLEE
-----END SSH SIGNATURE-----
)"}},
    {"of another app", {R"(# DuoLoader 1.2.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgjjDTKRfLzjWLf+rDHNJDCJjkLn
5qu5S4GKMqWNhDhMsAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAMdYXjgKELOMs1E+3QK72MRiUBmfjtdNp8efPeAoG7yrl4hHOCiC/bE
mbVN8ms50DG21O+3xVVeS/9sSTxOkNDA==
-----END SSH SIGNATURE-----
)"}},
  };
}  // namespace signed_lists
