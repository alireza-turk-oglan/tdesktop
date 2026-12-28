/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/layers/generic_box.h"

namespace Window {
class SessionController;
} // namespace Window

// Opens the profile of a user, a group or a channel by the numeric id
// or by the phone number.
void FindByIdBox(
	not_null<Ui::GenericBox*> box,
	not_null<Window::SessionController*> controller);
