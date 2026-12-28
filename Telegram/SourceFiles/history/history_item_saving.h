/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class HistoryItem;

// The one check for the fork features that save or copy a message. It is
// false for self-destructing media and where saving is restricted.
[[nodiscard]] bool AllowsContentSaving(not_null<const HistoryItem*> item);
