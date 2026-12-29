/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_account_details.h"

#include "base/unixtime.h"
#include "boxes/message_json_box.h"
#include "countries/countries_instance.h"
#include "data/data_birthday.h"
#include "data/data_channel.h"
#include "data/data_own_phone.h"
#include "data/data_peer_values.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "lang/lang_tag.h"
#include "main/main_session.h"
#include "menu/menu_details_list.h"
#include "menu/menu_submenu_placement.h"
#include "ui/text/format_values.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_chat.h"
#include "styles/style_menu_icons.h"

namespace Menu {
namespace {

[[nodiscard]] QString FormatDataCenter(not_null<UserData*> user) {
	// A photo that was set for a contact isn't in the data center of theirs.
	if (user->hasPersonalPhoto()) {
		return QString();
	}
	return FormatDetailsPhotoDc(user);
}

[[nodiscard]] Details CollectAccount(not_null<UserData*> user) {
	auto result = Details();
	const auto deleted = user->isInaccessible();
	const auto person = !deleted && !user->isBot();
	result.addPeer(
		tr::lng_message_details_chat_name,
		tr::lng_message_details_chat_id,
		user);
	result.add(tr::lng_account_details_usernames, FormatDetailsUsernames(
		user,
		user->usernames()));
	if (const auto phone = user->phone(); !phone.isEmpty()) {
		result.add(
			tr::lng_new_contact_phone_number,
			Fork::PhoneWithoutDigits(Ui::FormatPhone(phone)));
	}
	result.add(tr::lng_message_details_type, (deleted
		? tr::lng_deleted(tr::now)
		: user->isBot()
		? tr::lng_account_details_bot(tr::now)
		: tr::lng_account_details_user(tr::now)));
	if (person) {
		result.add(
			tr::lng_account_details_premium,
			FormatDetailsYesNo(user->isPremium()));
	}
	result.add(
		tr::lng_account_details_verified,
		FormatDetailsYesNo(user->isVerified()));
	result.addYes(tr::lng_account_details_support, user->isSupport());
	result.addYes(tr::lng_account_details_scam, user->isScam());
	result.addYes(tr::lng_account_details_fake, user->isFake());
	if (person && user->wasFullUpdated()) {
		result.add(
			tr::lng_account_details_unofficial,
			FormatDetailsYesNo(user->unofficialSecurityRisk()));
	}
	result.add(
		tr::lng_account_details_restriction,
		user->computeUnavailableReason());
	if (person && !user->isSelf()) {
		result.add(tr::lng_account_details_contact, (user->isMutualContact()
			? tr::lng_account_details_mutual(tr::now)
			: FormatDetailsYesNo(user->isContact())));
		result.addYes(
			tr::lng_account_details_close_friend,
			user->isCloseFriend());
	}
	if (const auto info = user->botInfo.get(); info && !deleted) {
		result.addCount(
			tr::lng_account_details_monthly_users,
			info->activeUsers);
		result.add(
			tr::lng_account_details_reads_all,
			FormatDetailsYesNo(info->readsAllHistory));
		result.add(
			tr::lng_account_details_joins_groups,
			FormatDetailsYesNo(!info->cantJoinGroups));
	}
	if (const auto status = user->emojiStatusId().documentId) {
		result.add(
			tr::lng_account_details_emoji_status,
			QString::number(status));
	}
	result.add(tr::lng_account_details_photo_dc, FormatDataCenter(user));
	return result;
}

// What the server doesn't show to the current user is left out.
[[nodiscard]] Details CollectProfile(not_null<UserData*> user) {
	auto result = Details();
	result.add(tr::lng_info_bio_label, user->about());
	result.add(
		tr::lng_info_birthday_label,
		Data::BirthdayText(user->birthday()));
	if (!user->isInaccessible() && !user->isBot() && !user->isSelf()) {
		result.add(
			tr::lng_account_details_last_seen,
			Data::OnlineText(user, base::unixtime::now()));
	}
	result.addCount(
		tr::lng_new_contact_common_groups,
		user->commonChatsCount());
	result.addCount(tr::lng_account_details_gifts, user->peerGiftsCount());
	if (const auto rating = user->starsRating()) {
		result.add(
			tr::lng_account_details_stars_rating,
			tr::lng_account_details_stars_level(
				tr::now,
				lt_level,
				QString::number(rating.level),
				lt_stars,
				Lang::FormatCountDecimal(rating.stars)));
	}
	if (const auto channelId = user->personalChannelId()) {
		result.add(
			tr::lng_message_details_channel,
			user->owner().channel(channelId)->name());
	}
	const auto month = user->registrationMonth();
	const auto year = user->registrationYear();
	if (month && year) {
		result.add(
			tr::lng_new_contact_registration,
			langMonthOfYearFull(month, year));
	}
	if (const auto code = user->phoneCountryCode(); !code.isEmpty()) {
		result.add(
			tr::lng_account_details_country,
			Countries::Instance().countryNameByISO2(code));
	}
	if (const auto date = user->nameChangeDate()) {
		result.add(
			tr::lng_account_details_name_changed,
			FormatDetailsDate(date));
	}
	if (const auto date = user->photoChangeDate()) {
		result.add(
			tr::lng_account_details_photo_changed,
			FormatDetailsDate(date));
	}
	return result;
}

// What the current user can do with the account.
[[nodiscard]] Details CollectContacting(not_null<UserData*> user) {
	auto result = Details();
	if (!user->wasFullUpdated()) {
		result.add(
			tr::lng_account_details_messages,
			tr::lng_contacts_loading(tr::now));
		return result;
	}
	const auto allowed = [](bool value) {
		return value
			? tr::lng_account_details_allowed(tr::now)
			: tr::lng_account_details_not_allowed(tr::now);
	};
	const auto stars = user->starsPerMessage();
	result.add(tr::lng_account_details_messages, (stars > 0)
		? tr::lng_account_details_for_stars(
			tr::now,
			lt_stars,
			Lang::FormatCountDecimal(stars))
		: user->requiresPremiumToWrite()
		? tr::lng_account_details_needs_premium(tr::now)
		: allowed(true));
	result.add(
		tr::lng_account_details_voice,
		allowed(!(user->flags() & UserDataFlag::VoiceMessagesForbidden)));
	result.add(
		tr::lng_account_details_calls,
		allowed(user->callsStatus() == UserData::CallsStatus::Enabled));
	result.add(
		tr::lng_account_details_read_time,
		FormatDetailsYesNo(user->readDatesPrivate()));
	result.add(
		tr::lng_account_details_blocked,
		FormatDetailsYesNo(user->isBlocked()));
	return result;
}

} // namespace

void FillAccountDetails(
		not_null<Ui::PopupMenu*> menu,
		not_null<UserData*> user,
		not_null<Window::SessionController*> controller) {
	const auto addSection = [&](
			const QString &title,
			const style::icon &icon,
			Details (*collect)(not_null<UserData*>)) {
		const auto section = menu->ensureSubmenu(
			menu->addAction(title, Fn<void()>(), &icon),
			st::messageDetailsMenu);
		FillDetailsSubmenu(section, user, [=] {
			return collect(user);
		}, controller);
	};
	addSection(
		tr::lng_account_details_account(tr::now),
		st::menuIconProfile,
		CollectAccount);
	addSection(
		tr::lng_account_details_profile(tr::now),
		st::menuIconInfo,
		CollectProfile);
	if (!user->isInaccessible() && !user->isBot() && !user->isSelf()) {
		addSection(
			tr::lng_account_details_contacting(tr::now),
			st::menuIconPermissions,
			CollectContacting);
	}
	menu->addSeparator();
	menu->addAction(tr::lng_message_details_json(tr::now), [=] {
		controller->show(Box(AccountJsonBox, controller, user));
	}, &st::menuIconFile);
	KeepSubmenusAside(menu);
	user->updateFull();
}

} // namespace Menu
