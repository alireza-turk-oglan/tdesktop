/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class HistoryItem;

namespace Data {

struct ApiField {
	QString name;
	QString value; // Empty if only a bot itself can know the value.
};

// The names and the values as each of the two APIs gives them.
[[nodiscard]] std::vector<ApiField> TelegramApiFields(
	not_null<HistoryItem*> item);
[[nodiscard]] std::vector<ApiField> BotApiFields(
	not_null<HistoryItem*> item);

} // namespace Data
