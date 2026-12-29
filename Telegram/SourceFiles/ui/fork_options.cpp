/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/fork_options.h"

#include "base/options.h"

namespace Fork {
namespace {

using Toggle = base::options::toggle;

Toggle OptionHidePhones({
	.id = "fork-hide-phones",
	.name = "Blur my phone number",
});
Toggle OptionCopyTextPart({
	.id = "fork-copy-text-part",
	.name = "Copy part of text",
	.defaultValue = true,
});
Toggle OptionSearchSelected({
	.id = "fork-search-selected",
	.name = "Search selected text",
	.defaultValue = true,
});
Toggle OptionCopySticker({
	.id = "fork-copy-sticker",
	.name = "Copy Sticker",
	.defaultValue = true,
});
Toggle OptionSaveAsGif({
	.id = "fork-save-as-gif",
	.name = "Save as .gif",
	.defaultValue = true,
});
Toggle OptionMessageShot({
	.id = "fork-message-shot",
	.name = "Shot",
	.defaultValue = true,
});
Toggle OptionMessageDetails({
	.id = "fork-message-details",
	.name = "Message details",
	.defaultValue = true,
});
Toggle OptionCopyEmojiId({
	.id = "fork-copy-emoji-id",
	.name = "Copy emoji ID",
	.defaultValue = true,
});
Toggle OptionMemberInfo({
	.id = "fork-member-info",
	.name = "Member info in groups and channels",
	.defaultValue = true,
});
Toggle OptionMessagesFrom({
	.id = "fork-messages-from",
	.name = "Messages of one person",
	.defaultValue = true,
});
Toggle OptionTurkDownloader({
	.id = "fork-turk-downloader",
	.name = "Tg Downloader",
	.defaultValue = true,
});
Toggle OptionForwardsCount({
	.id = "fork-forwards-count",
	.name = "Forwards count",
	.defaultValue = true,
});
Toggle OptionPeerIds({
	.id = "fork-peer-ids",
	.name = "Numeric ID in profiles",
	.defaultValue = true,
});
Toggle OptionAccountDetails({
	.id = "fork-account-details",
	.name = "Account details in profiles",
	.defaultValue = true,
});
Toggle OptionFindById({
	.id = "fork-find-by-id",
	.name = "Find by ID in the main menu",
	.defaultValue = true,
});
Toggle OptionMutualContacts({
	.id = "fork-mutual-contacts",
	.name = "Mark mutual contacts",
	.defaultValue = true,
});
Toggle OptionHighQualityVoice({
	.id = "fork-high-quality-voice",
	.name = "High quality voice messages",
	.defaultValue = true,
});
Toggle OptionNoLinkPreviews({
	.id = "fork-no-link-previews",
	.name = "Send links without a preview",
});
Toggle OptionFastTransfers({
	.id = "fork-fast-transfers",
	.name = "Faster downloads and uploads",
	.defaultValue = true,
});
Toggle OptionStrangerLinks({
	.id = "fork-stranger-links",
	.name = "Links and buttons from strangers",
	.defaultValue = true,
});

[[nodiscard]] Toggle &Lookup(Option option) {
	switch (option) {
	case Option::HidePhones: return OptionHidePhones;
	case Option::CopyTextPart: return OptionCopyTextPart;
	case Option::SearchSelected: return OptionSearchSelected;
	case Option::CopySticker: return OptionCopySticker;
	case Option::CopyEmojiId: return OptionCopyEmojiId;
	case Option::SaveAsGif: return OptionSaveAsGif;
	case Option::MessageShot: return OptionMessageShot;
	case Option::MessageDetails: return OptionMessageDetails;
	case Option::MessagesFrom: return OptionMessagesFrom;
	case Option::MemberInfo: return OptionMemberInfo;
	case Option::TurkDownloader: return OptionTurkDownloader;
	case Option::ForwardsCount: return OptionForwardsCount;
	case Option::PeerIds: return OptionPeerIds;
	case Option::AccountDetails: return OptionAccountDetails;
	case Option::FindById: return OptionFindById;
	case Option::MutualContacts: return OptionMutualContacts;
	case Option::HighQualityVoice: return OptionHighQualityVoice;
	case Option::NoLinkPreviews: return OptionNoLinkPreviews;
	case Option::FastTransfers: return OptionFastTransfers;
	case Option::StrangerLinks: return OptionStrangerLinks;
	}
	Unexpected("Option in Fork::Lookup.");
}

} // namespace

bool Enabled(Option option) {
	return Lookup(option).value();
}

rpl::producer<bool> EnabledValue(Option option) {
	return rpl::single(rpl::empty) | rpl::then(
		Changes(option)
	) | rpl::map([=] {
		return Enabled(option);
	}) | rpl::distinct_until_changed();
}

rpl::producer<> Changes(Option option) {
	return Lookup(option).changes();
}

void SetEnabled(Option option, bool enabled) {
	Lookup(option).set(enabled);
}

} // namespace Fork
