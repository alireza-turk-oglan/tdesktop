/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/layers/generic_box.h"

class PeerData;
class UserData;

namespace Ui {
class PopupMenu;
class Show;
} // namespace Ui

// The role, the dates and the rights of the user in the group or channel.
void MemberInfoBox(
	not_null<Ui::GenericBox*> box,
	not_null<PeerData*> peer,
	not_null<UserData*> user);

// Added only for users in groups and channels.
void AddMemberInfoAction(
	not_null<Ui::PopupMenu*> menu,
	not_null<PeerData*> peer,
	not_null<PeerData*> participant,
	std::shared_ptr<Ui::Show> show);
