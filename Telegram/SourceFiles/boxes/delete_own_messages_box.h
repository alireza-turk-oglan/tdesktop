/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/layers/generic_box.h"

class PeerData;

[[nodiscard]] bool CanDeleteOwnMessages(not_null<PeerData*> peer);

// Counts the messages, asks to confirm and deletes them for everyone.
// Closing the box stops the deletion.
void DeleteOwnMessagesBox(
	not_null<Ui::GenericBox*> box,
	not_null<PeerData*> peer);
