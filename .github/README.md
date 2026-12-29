# Telegram Desktop, unofficial build

**English** | [فارسی](README.fa.md)

This is a personal fork of [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) for 64-bit Windows. It is the regular Telegram app with a few additions, and it follows the stable Telegram releases.

It is not made or endorsed by Telegram.

**[Download the latest version](https://github.com/alireza-turk-oglan/tdesktop/releases/latest)**

## What is added

Most of these can be turned on and off in **Tg Settings** in the main menu.

- **Numeric ID.** Profiles of users, groups and channels show the numeric ID in the same format as the Telegram Bot API. Click it to copy.
- **Mutual contacts.** A ⇄ mark in the contacts list and in the profile shows who has you in their contacts too.
- **Persian (Jalali) calendar.** Dates in chats, the chats list, last seen and the calendar are Persian, such as `2 Dey` and `1405/10/02`. Times are shown as in Iran too. It is on by default. To turn it off, use **Persian (Jalali) calendar** in **Tg Settings** and restart the app.
- **Copy part of text.** Right-click a message and choose it to open the text in a window, select any part and copy it. Works for messages, captions and formatted messages. Persian and Arabic digits become English ones. It isn't available where saving and copying are restricted.
- **Copy Sticker.** Right-click a sticker and choose it, then press `Ctrl+V` in any chat of the same account. The sticker is sent right away.
- **Save as .gif.** Telegram keeps GIFs as videos. This saves one as a real `.gif` file, up to 640 pixels on the longer side.
- **Search selected text.** Select a part of a message, right-click it and choose **Search selected text** to find it in the same chat.
- **Left-aligned English lines.** In rich messages that start in Persian, the lines in English, links and usernames are aligned to the left.
- **Shot.** Makes one picture of a message or of several selected ones, with switches for the background, dates, reactions and the badge next to the name. It isn't available where saving and copying are restricted.
- **Tg Downloader.** Saves all the selected photos, videos, files and voice messages to one folder per day, then lets you send them as one ZIP. It isn't shown for self-destructing media or where saving is restricted. Its page in the main menu lists the downloaded files and the queue, with filters by type and by chat. The queue is kept after a restart.
- **Message details.** A menu with the details of the message (sent and edited time, sender and more), its file (size, resolution, average bitrate) and its group or channel. **Telegram API** and **Bot API** show the IDs and the other values under the names each API uses. Click any of them to copy it. **Telegram API JSON** shows the whole message as Telegram sends it, and **Bot API JSON** shows it in the format that bots get, except where saving is restricted. Drag a side of the window to make it wider.
- **Account details.** In the menu of a profile: the ID, usernames, phone, Premium, contact and data center of the photo, and the bio, date of birth, last seen, common groups and gifts, as far as Telegram shows them to you. The registration month, the country of the number and the last changes of the name and photo come mostly for people who just wrote to you. Click any of them to copy it, or open all of it as JSON.
- **Member info.** In the menu of a message in a group, and of a person in the members, admins or banned list of a group or channel: the role, tag, date of joining, promotion or restriction, who did it, and the rights the person has. Telegram shows some of it only to admins.
- **Copy emoji ID.** Copies the IDs of the Premium emoji in a message, each one or all of them.
- **Messages of one person.** In a group, right-click a message and choose **Messages from …**.
- **Delete my messages.** Removes all your own messages from a group, after a confirmation.
- **Search by ID or phone.** The chats search finds people, groups and channels that the app already knows by their numeric ID, and people by phone number if their privacy settings allow it. **Find by ID** in the main menu does the same and says why nothing was found.
- **Blur my phone number.** Covers the numbers of your own accounts in settings, profiles and contact cards with the Telegram spoiler effect. Numbers of other people are shown as usual. It is off by default.
- **Accounts list in Info.** The list in **Settings > Info** can be collapsed with an arrow, like in the main menu.
- **High quality voice messages.** Your voice messages are recorded in 256 kbps instead of 32, so their files are larger. Turn it off in **Tg Settings** to record like Telegram does.
- **Links without a preview.** Turn on **Send links without a preview** in **Tg Settings**, and the links you send get no preview. It is off by default.
- **Links and buttons from strangers.** Telegram turns off the links and hides the inline buttons in messages of people who aren't in your contacts until you add or accept them. Here they work right away, so check a link or a button before you open it. Turn it off in **Tg Settings** to get the behavior of Telegram back.
- **Faster downloads and uploads.** Files are transferred over up to 16 connections instead of 8, and start with 4 instead of 1. The speed limits of Telegram itself stay. Turn it off in **Tg Settings** if your connection gets unstable.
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
