# Telegram Desktop, unofficial build

**English** | [فارسی](README.fa.md)

This is a personal fork of [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) for 64-bit Windows. It is the regular Telegram app with a few additions, and it follows the stable Telegram releases.

It is not made or endorsed by Telegram.

**[Download the latest version](https://github.com/alireza-turk-oglan/tdesktop/releases/latest)**

## What is added

- **Messages:** copy a part of the text, message details with JSON, a picture of messages (Shot), copying stickers and saving GIFs as `.gif`.
- **Downloads:** Tg Downloader with a queue, and faster transfers.
- **People and groups:** numeric IDs, account details, and the role and rights of members.
- **App:** Persian calendar, blurring your own phone number, and updates from this repository.

**[See all the additions](FEATURES.md)**

## Install

Take one of these files from the [latest release](https://github.com/alireza-turk-oglan/tdesktop/releases/latest):

| File | Use it when |
| --- | --- |
| `telegram-setup-win-x64-….exe` | You want a normal installation. It replaces an installed official Telegram Desktop and keeps its accounts. |
| `telegram-portable-win-x64-….zip` | You don't want to install anything. It keeps its data separately, so you need to log in again. |

The other files in a release are used by the automatic updates, you don't need to download them.

The installer has no code signing certificate, so Windows may show a warning when you run it.

There are no builds for macOS, Linux or 32-bit Windows. For those, use the [official app](https://desktop.telegram.org).

## License

The source code is published under GPLv3 with OpenSSL exception, the same as Telegram Desktop. See [LICENSE](../LICENSE) and [LEGAL](../LEGAL).

The [original README](../README.md) has the third-party libraries and the instructions for building on your own computer.
