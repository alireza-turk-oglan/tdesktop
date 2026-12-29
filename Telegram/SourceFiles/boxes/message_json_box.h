/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/layers/generic_box.h"

class HistoryItem;
class PeerData;
class UserData;

namespace Main {
class Session;
} // namespace Main

namespace Window {
class SessionController;
} // namespace Window

// The message has to be one that can be copied and saved.
[[nodiscard]] bool CanShowMessageJson(not_null<HistoryItem*> item);

[[nodiscard]] QString ApiObjectJson(const mtpBuffer &buffer);

enum class MessageJsonType {
	TelegramApi, // As it was received from the server.
	BotApi,
};

// Requests the message from the server. Drag a side to change the width.
void MessageJsonBox(
	not_null<Ui::GenericBox*> box,
	not_null<Window::SessionController*> controller,
	FullMsgId itemId,
	MessageJsonType type);

// Requests the full information about the user from the server.
void AccountJsonBox(
	not_null<Ui::GenericBox*> box,
	not_null<Window::SessionController*> controller,
	not_null<UserData*> user);

// Requests the full information about the group or channel.
void ChatJsonBox(not_null<Ui::GenericBox*> box, not_null<PeerData*> peer);

// Shows the JSON that is already received.
void JsonBox(
	not_null<Ui::GenericBox*> box,
	not_null<Main::Session*> session,
	const QString &json);
