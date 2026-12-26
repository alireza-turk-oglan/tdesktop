# Telegram Desktop, unofficial build

**English** | [فارسی](README.fa.md)

This is a personal fork of [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) for 64-bit Windows. It is the regular Telegram app with a few additions, and it follows the stable Telegram releases.

It is not made or endorsed by Telegram.

**[Download the latest version](https://github.com/alireza-turk-oglan/tdesktop/releases/latest)**

## What is added

- **Numeric ID.** Profiles of users, groups and channels show the numeric ID in the same format as the Telegram Bot API. Click it to copy.
- **Mutual contacts.** A ⇄ mark in the contacts list and in the profile shows who has you in their contacts too.
- **Persian (Jalali) calendar.** Dates in chats, the chats list, last seen and the calendar are Persian, such as `2 Dey` and `1405/10/02`. It is on by default. To turn it off, use **Settings > Advanced > Persian (Jalali) calendar** and restart the app.
- **Its own updates.** The app gets its updates from the releases of this repository, not from Telegram, so an update doesn't remove these additions.

## Install

Take one of these files from the [latest release](https://github.com/alireza-turk-oglan/tdesktop/releases/latest):

| File | Use it when |
| --- | --- |
| `telegram-setup-win-x64-….exe` | You want a normal installation. It replaces an installed official Telegram Desktop and keeps its accounts. |
| `telegram-portable-win-x64-….zip` | You don't want to install anything. It keeps its data separately, so you need to log in again. |

The other files in a release are used by the automatic updates, you don't need to download them.

The installer has no code signing certificate, so Windows may show a warning when you run it.

There are no builds for macOS, Linux or 32-bit Windows. For those, use the [official app](https://desktop.telegram.org).

## How it is built

Everything is built from this source code by [GitHub Actions](https://github.com/alireza-turk-oglan/tdesktop/actions):

- **Build Release** checks for a new stable Telegram version every two days, combines it with the changes of this fork and publishes a release. It also runs when code in the `dev` branch changes.
- **Build Test** is started by hand on any branch and publishes a pre-release for testing. Installed apps don't get it as an update.

To run these builds in your own fork, enable Actions and add three repository secrets: `TELEGRAM_API_ID` and `TELEGRAM_API_HASH` from [my.telegram.org](https://my.telegram.org), and `FORK_UPDATE_SECRET`, a long random string that signs the updates. Don't change the last one later, or installed apps will stop accepting updates.

## License

The source code is published under GPLv3 with OpenSSL exception, the same as Telegram Desktop. See [LICENSE](../LICENSE) and [LEGAL](../LEGAL).

The [original README](../README.md) has the third-party libraries and the instructions for building on your own computer.
