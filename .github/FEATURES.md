# What is added

**English** | [فارسی](FEATURES.fa.md)

All the additions of [this fork](README.md) to Telegram Desktop. Most of them can be turned on and off in **Tg Settings** in the main menu.

## Messages and stickers

- **Tg Tools.** The additions to the menu of a message are together in this submenu, so the menu stays short. Submenus open where they don't cover the menus before them, as far as the screen has room.
- **Copy part of text.** Right-click a message and choose it to open the text in a window, select any part and copy it. Works for messages, captions and formatted messages. Persian and Arabic digits become English ones. It isn't available where saving and copying are restricted.
- **Search selected text.** Select a part of a message, right-click it and choose **Search selected text** to find it in the same chat.
- **Copy emoji ID.** Copies the IDs of the Premium emoji in a message, each one or all of them. It is also in the right-click menu of an emoji in the emoji panel and in the window of a pack.
- **Copy Sticker.** Right-click a sticker and choose it, then press `Ctrl+V` in any chat of the same account. The sticker is sent right away.
- **Save as .gif.** Telegram keeps GIFs as videos. This saves one as a real `.gif` file, up to 640 pixels on the longer side.
- **Shot.** Makes one picture of a message or of several selected ones, with switches for the background, dates, reactions and the badge next to the name. The picture is 4K wide, a very long one gets smaller to fit. It isn't available where saving and copying are restricted.
- **Message details.** A menu with the details of the message (sent and edited time, sender and more), its file (size, resolution, average bitrate) and its group or channel. **Telegram API** and **Bot API** show the IDs and the other values under the names each API uses. Click any of them to copy it. In **JSON**, **Telegram API** shows the whole response of Telegram about the message, with nothing left out, and **Bot API** shows it in the format that bots get, except where saving is restricted. Drag a side of the window to make it wider.
- **Messages of one person.** In a group, right-click a message and choose **Messages from …**.
- **Delete my messages.** Removes all your own messages from a group, after a confirmation.
- **Left-aligned English lines.** In rich messages that start in Persian, the lines in English, links and usernames are aligned to the left.
- **Links and buttons from strangers.** Telegram turns off the links and hides the inline buttons in messages of people who aren't in your contacts until you add or accept them. Here they work right away, so check a link or a button before you open it. Turn it off in **Tg Settings** to get the behavior of Telegram back.
- **Links without a preview.** Turn on **Send links without a preview** in **Tg Settings**, and the links you send get no preview. It is off by default.
- **High quality voice messages.** Your voice messages are recorded in 256 kbps instead of 32, so their files are larger. Turn it off in **Tg Settings** to record like Telegram does.
- **Forwards count.** Channel posts show how many times they were forwarded.
- **More recent stickers.** All the recent stickers that Telegram keeps are shown.

## Downloads and uploads

- **Tg Downloader.** Saves all the selected photos, videos, files and voice messages to one folder per day, then lets you send them as one ZIP. It isn't shown for self-destructing media or where saving is restricted. Its page in the main menu lists the downloaded files and the queue, with filters by type and by chat. The queue is kept after a restart.
- **Faster downloads and uploads.** Files are transferred over up to 16 connections instead of 8, and start with 4 instead of 1. The speed limits of Telegram itself stay. Turn it off in **Tg Settings** if your connection gets unstable.

## People, groups and channels

- **Numeric ID.** Profiles of users, groups and channels show the numeric ID in the same format as the Telegram Bot API. Click it to copy.
- **Account details.** In the menu of a profile: the ID, usernames, phone, Premium, contact and data center of the photo, and the bio, date of birth, last seen, common groups and gifts, as far as Telegram shows them to you. It also shows the Stars rating, a restriction and its reason, and whether Telegram marked the account as using an unofficial app. **Contacting** shows if you can message, call or send voice messages to the person, and if they hide the read time. The registration month, the country of the number and the last changes of the name and photo come mostly for people who just wrote to you. Click any of them to copy it, or open all of it as JSON.
- **Group and channel details.** In the menu of a profile: the ID, link, members and how many are online, linked chat, boost level, the date it was created and the date you joined, and settings such as slow mode, hidden members and restricted copying, also as JSON. Counts of admins, restricted and banned people come only to admins.
- **Member info.** In the menu of a message in a group, and of a person in the members, admins or banned list of a group or channel: the role, tag, date of joining, promotion or restriction, who did it, and the rights the person has. In groups it also counts the messages of the person, with photos, videos, voice messages, files and links, and shows the first and the last one. **JSON** opens everything Telegram sent for this window: the membership, the full profile and the message counts. Telegram shows some of it only to admins.
- **Mutual contacts.** A ⇄ mark in the contacts list and in the profile shows who has you in their contacts too.
- **Search by ID or phone.** The chats search finds people, groups and channels that the app already knows by their numeric ID, and people by phone number if their privacy settings allow it. **Find by ID** in the main menu does the same and says why nothing was found.

## App

- **Persian (Jalali) calendar.** Dates in chats, the chats list, last seen and the calendar are Persian, such as `2 Dey` and `1405/10/02`. Times are shown as in Iran too. It is on by default. To turn it off, use **Persian (Jalali) calendar** in **Tg Settings** and restart the app.
- **Blur my phone number.** Covers the numbers of your own accounts in settings, profiles and contact cards with the Telegram spoiler effect. Numbers of other people are shown as usual. It is off by default.
- **Accounts list in Info.** The list in **Settings > Info** can be collapsed with an arrow, like in the main menu.
- **Its own updates.** The app gets its updates from the releases of this repository, not from Telegram, so an update doesn't remove these additions.
