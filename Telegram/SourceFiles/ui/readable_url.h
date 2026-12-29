/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {

class InputField;

// Shows the letters of http(s) links in the text, like Persian ones, instead
// of their percent-encoding. The links still lead to the same pages.
[[nodiscard]] QString WithReadableUrls(const QString &text);

// Returns false if there is nothing to change and a usual paste is needed.
bool PasteWithReadableUrls(
	not_null<InputField*> field,
	not_null<const QMimeData*> data);

} // namespace Ui
