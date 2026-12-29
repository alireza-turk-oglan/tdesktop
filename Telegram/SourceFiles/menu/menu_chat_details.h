/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class PeerData;

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Menu {

class Details;

// What the server hasn't sent yet or doesn't show to the user is left out.
[[nodiscard]] Details CollectChatDetails(not_null<PeerData*> peer);

// What Telegram sends about the group or channel, and the same as JSON.
void FillChatDetails(
	not_null<Ui::PopupMenu*> menu,
	not_null<PeerData*> peer,
	not_null<Window::SessionController*> controller);

} // namespace Menu
