/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class UserData;

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Menu {

// What Telegram sends about the user, and the same as JSON.
void FillAccountDetails(
	not_null<Ui::PopupMenu*> menu,
	not_null<UserData*> user,
	not_null<Window::SessionController*> controller);

} // namespace Menu
