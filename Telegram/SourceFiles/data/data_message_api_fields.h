/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class HistoryItem;

namespace Data {

enum class ApiFieldType {
	Plain,
	Date,
	Size,
};

struct ApiField {
	QString name;
	QString value; // Empty if only a bot itself can know the value.
	ApiFieldType type = ApiFieldType::Plain;
};

// The names and the values as each of the two APIs gives them.
[[nodiscard]] std::vector<ApiField> TelegramApiFields(
	not_null<HistoryItem*> item);
[[nodiscard]] std::vector<ApiField> BotApiFields(
	not_null<HistoryItem*> item);

// The app doesn't receive it, so it is made from the message. It doesn't
// have the values that are different for each bot, such as file_id.
[[nodiscard]] QString BotApiJson(
	not_null<HistoryItem*> item,
	const MTPMessage &message);

} // namespace Data
