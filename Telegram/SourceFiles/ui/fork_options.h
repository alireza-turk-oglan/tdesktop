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
	CopyTextPart,
	SearchSelected,
	CopySticker,
	CopyEmojiId,
	SaveAsGif,
	MessageShot,
	MessageDetails,
	MessagesFrom,
	MemberInfo,
	TurkDownloader,
	ForwardsCount,
	PeerIds,
	AccountDetails,
	FindById,
	MutualContacts,
	HighQualityVoice,
	NoLinkPreviews,
	FastTransfers,
	StrangerLinks,
};

[[nodiscard]] bool Enabled(Option option);
[[nodiscard]] rpl::producer<bool> EnabledValue(Option option);
[[nodiscard]] rpl::producer<> Changes(Option option);
void SetEnabled(Option option, bool enabled);

} // namespace Fork
