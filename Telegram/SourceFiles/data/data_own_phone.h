/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Fork {

// True only for numbers of the accounts logged in to this app.
[[nodiscard]] bool HidePhone(const QString &phone);

[[nodiscard]] TextWithEntities PhoneWithSpoiler(const QString &phone);
[[nodiscard]] QString PhoneWithoutDigits(QString phone);

} // namespace Fork
