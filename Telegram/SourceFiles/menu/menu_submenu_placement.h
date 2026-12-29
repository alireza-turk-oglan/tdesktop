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

namespace Menu {

// Submenus open on the side of the screen where they and their own submenus
// don't cover the menus that are already shown. Pass the menu or any submenu.
void KeepSubmenusAside(not_null<Ui::PopupMenu*> menu);

} // namespace Menu
