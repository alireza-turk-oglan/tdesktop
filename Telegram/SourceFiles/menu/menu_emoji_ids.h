/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/widgets/menu/menu_add_action_callback.h"

class DocumentData;
class HistoryItem;

namespace Ui {
class PopupMenu;
class Show;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Menu {

// Copies the IDs of the custom emoji in the text of the message or album.
void AddCopyEmojiIdsAction(
	not_null<Ui::PopupMenu*> menu,
	not_null<HistoryItem*> item,
	not_null<Window::SessionController*> controller);

// Copies the ID of one custom emoji, for the emoji panel and the pack box.
void AddCopyEmojiIdAction(
	const Ui::Menu::MenuCallback &addAction,
	std::shared_ptr<Ui::Show> show,
	not_null<DocumentData*> document,
	const style::icon *icon);

} // namespace Menu
