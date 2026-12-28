/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class HistoryItem;

namespace Main {
class Session;
} // namespace Main

// The one check for the fork features that save or copy a message. It is
// false for self-destructing media and where saving is restricted.
[[nodiscard]] bool AllowsContentSaving(not_null<const HistoryItem*> item);

// All the messages with their whole albums from the oldest to the newest,
// or nothing if one of them can't be saved or copied.
[[nodiscard]] HistoryItemsList ResolveItemsForSaving(
	not_null<Main::Session*> session,
	const MessageIdsList &ids);
