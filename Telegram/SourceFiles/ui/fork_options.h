/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Fork {

enum class Option {
	HidePhones,
	MessageShot,
	MessageDetails,
	MessagesFrom,
	TurkDownloader,
	ForwardsCount,
	PeerIds,
	FindById,
	MutualContacts,
	HighQualityVoice,
	NoLinkPreviews,
};

[[nodiscard]] bool Enabled(Option option);
[[nodiscard]] rpl::producer<bool> EnabledValue(Option option);
[[nodiscard]] rpl::producer<> Changes(Option option);
void SetEnabled(Option option, bool enabled);

[[nodiscard]] TextWithEntities PhoneWithSpoiler(const QString &phone);
[[nodiscard]] QString PhoneWithoutDigits(QString phone);

} // namespace Fork
