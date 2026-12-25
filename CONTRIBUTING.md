# Contributing

Bug reports, test results from real hardware and pull requests are welcome.

## Reporting a problem

[Open an issue](https://github.com/DerekDefense/DuoShine/issues/new/choose) and include:

- the operating system, the graphics card and DuoShine's version,
- the client: DuoLight or another Moonlight client, with its version,
- on SteamOS, the output of `duoshine check` and `duoshine log`. Both remove names and addresses, but read them before sharing.

Please don't report problems with DuoShine to LizardByte. If a problem also occurs with Sunshine itself, it belongs [there](https://github.com/LizardByte/Sunshine/issues).

Security problems: see [Security and privacy](docs/security.md#reporting-a-problem).

## Pull requests

- [Development](docs/development.md) explains the structure, the tests and how to update Sunshine.
- For larger changes, open an issue first. What would help every Sunshine user is best contributed to [Sunshine](https://github.com/LizardByte/Sunshine).
- Keep changes to Sunshine's files small, and mark them with `duoshine` in a comment.
- Follow Sunshine's code style (`.clang-format`), and add a test where a mistake would be costly or hard to notice.
- Name the source of everything that isn't your own. It has to be compatible with GPL-3.0.

Contributions are accepted under the project's [licence](LICENSE).
