/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Menu {

// Searches for the text in the chat or the topic of the item.
void AddSearchSelectedAction(
	not_null<Ui::PopupMenu*> menu,
	not_null<HistoryItem*> item,
	const QString &text,
	not_null<Window::SessionController*> controller);

} // namespace Menu
