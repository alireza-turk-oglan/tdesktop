# Telegram Desktop, unofficial build

**English** | [فارسی](README.fa.md)

This is a personal fork of [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) for 64-bit Windows. It is the regular Telegram app with a few additions, and it follows the stable Telegram releases.

It is not made or endorsed by Telegram.

**[Download the latest version](https://github.com/alireza-turk-oglan/tdesktop/releases/latest)**

## What is added

Most of these can be turned on and off in **Settings > Extra features**.

- **Numeric ID.** Profiles of users, groups and channels show the numeric ID in the same format as the Telegram Bot API. Click it to copy.
- **Mutual contacts.** A ⇄ mark in the contacts list and in the profile shows who has you in their contacts too.
- **Persian (Jalali) calendar.** Dates in chats, the chats list, last seen and the calendar are Persian, such as `2 Dey` and `1405/10/02`. Times are shown as in Iran too. It is on by default. To turn it off, use **Settings > Extra features > Persian (Jalali) calendar** and restart the app.
- **iOS style.** Message bubbles are rounder, with a curved tail, in the colors of your own theme. The message, chat and top bar menus have rounded corners, icons on the right and a red Delete.
- **Shot.** Makes one picture of a message or of several selected ones, with switches for the background, dates, reactions and the badge next to the name. It isn't available where saving and copying are restricted.
- **TurkDownloader.** Saves all the selected photos, videos, files and voice messages to one new folder, then lets you send them as one ZIP. It isn't shown for self-destructing media or where saving is restricted.
- **Message details.** A menu with the details of the message (sent and edited time, sender and more), its file (size, resolution, average bitrate) and its group or channel. Click any of them to copy it.
- **Messages of one person.** In a group, right-click a message and choose **Messages from …**.
- **Delete my messages.** Removes all your own messages from a group, after a confirmation.
- **Search by ID or phone.** The chats search finds people, groups and channels that the app already knows by their numeric ID, and people by phone number if their privacy settings allow it.
- **Blur phone numbers.** Covers your own number and the numbers of other people in settings, profiles and contact cards with the Telegram spoiler effect. Click a covered number in a profile to see it. It is off by default.
- **Forwards count.** Channel posts show how many times they were forwarded.
- **More recent stickers.** All the recent stickers that Telegram keeps are shown.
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

## License

The source code is published under GPLv3 with OpenSSL exception, the same as Telegram Desktop. See [LICENSE](../LICENSE) and [LEGAL](../LEGAL).

The [original README](../README.md) has the third-party libraries and the instructions for building on your own computer.
