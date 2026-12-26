/**
 * @file tests/unit/duoshine_signed_lists.h
 * @brief Lists of a release's files, signed by the real `ssh-keygen` with a key that was thrown away right after.
 */
#pragma once

#include <map>
#include <string>
#include <utility>

namespace signed_lists {
  const std::string KEY = R"(ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIDF+lYsUhSE2NK6wQOOJDny0Yopkdfc+nclnDMEYs6yU thrown away
)";
  const std::string OTHER_KEY = R"(ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIPRepWD3l+/KYghrsZQUEJt6r04WFQPU44zS+uq6MVfZ thrown away
)";

  const std::map<std::string, std::pair<std::string, std::string>> LISTS {
    {"1.0.3", {R"(# DerekDefense/DuoShine 1.0.3
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAD8sI6+GmNy9kJeuTfflWSuQmDzLSkbVsxiTiz35bg0G+L1oO1/Kb4i
GsSplq44Zdu1tZToT64YHkzQWGD+mhDQ==
-----END SSH SIGNATURE-----
)"}},
    {"1.1.0", {R"(# DerekDefense/DuoShine 1.1.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAescozzCDYt86S7XcQEk3O5K9cr9G/OjOwjJQ0rXJmoK2L2wqDlCnH2
Ryj8Hd4wHoXj2/DeSksf7m51EWlqHmBg==
-----END SSH SIGNATURE-----
)"}},
    {"1.1.1", {R"(# DerekDefense/DuoShine 1.1.1
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAlVJSDH/cXH10AomzDRa5kz0DaHwqFTrP7p10Kc9I3v3L7olEiOr5ZU
tMCiE2JqWDpTOjNwLyTSWJflB/oVUwCQ==
-----END SSH SIGNATURE-----
)"}},
    {"1.2.0", {R"(# DerekDefense/DuoShine 1.2.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAW7tHJOMagribuEVMwDiMVeDz15xBzE00Kas7hoDO2eKkyJwEoI5XuQ
Kk8ca3TclFgRF6ktfsMHsXQo4xyMKHAw==
-----END SSH SIGNATURE-----
)"}},
    {"1.3.0", {R"(# DerekDefense/DuoShine 1.3.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAnndXiFgkulllfxndi+8igcwl5FnQd0FXip32Wv8+V5SDk6qSFxGI+t
JDT7F/61p5QO8BH72Ir4Rg/mx0e5BEDA==
-----END SSH SIGNATURE-----
)"}},
    {"1.4.0", {R"(# DerekDefense/DuoShine 1.4.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABAnkZUOb8y8UhmoYd9L/1qOTBCyqV+tFCMxGEOSpMHBmBVmdH6+wHkt5
wMQo+OXdZR1CmOGwbw2y2IY1O+4V1LDg==
-----END SSH SIGNATURE-----
)"}},
    {"for something else", {R"(# DerekDefense/DuoShine 1.2.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAAEZmlsZQAAAAAAAAAGc2hhNTEyAAAAUwAAAAtzc2gtZWQyNTUx
OQAAAECC0vfk16chXwZclbf0/btHlf75tVLiCgA5KshAZIOmdLXut/xfB9fnS4W2tB+ka4
SVcfuPTRxt0rld6JF61vkH
-----END SSH SIGNATURE-----
)"}},
    {"of another app", {R"(# DerekDefense/DuoLoader 1.2.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABARwK2O7lfXZ6Fu9IdF0//Dhzzvfmy9F4VNjJ/HAbbE1FvYrk7QFM5tc
hK+mWac8BxjcssfCPrDG2fZtN6L6l8BA==
-----END SSH SIGNATURE-----
)"}},
    {"of another owner", {R"(# someone/DuoShine 1.2.0
# made from 0123456789abcdef0123456789abcdef01234567
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  duoshine-steamos.tar.gz
bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb  install.sh
)", R"(-----BEGIN SSH SIGNATURE-----
U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgMX6VixSFITY0rrBA44kOfLRiim
R19z6dyWcMwRizrJQAAAALZHVvLXJlbGVhc2UAAAAAAAAABnNoYTUxMgAAAFMAAAALc3No
LWVkMjU1MTkAAABA4Q/XFsDLfnU5qxiO0mYTnPP20rYWRyIHwUMi/Ux23nQ6d3tF6bNnSx
jlWNcpw+5KJ4rpxlO/twhhQXughv19CA==
-----END SSH SIGNATURE-----
)"}},
  };
}  // namespace signed_lists
