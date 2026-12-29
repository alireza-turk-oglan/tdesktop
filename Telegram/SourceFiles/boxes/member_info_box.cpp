/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/member_info_box.h"

#include "api/api_chat_participants.h"
#include "boxes/peers/edit_peer_permissions_box.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "menu/menu_details_list.h"
#include "mtproto/sender.h"
#include "ui/fork_options.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"

namespace {

using Type = Api::ChatParticipant::Type;

struct Member {
	Type type = Type::Member;
	QString rank;
	UserId by = 0;
	TimeId date = 0;
	TimeId subscription = 0;
	ChatAdminRights rights;
	ChatRestrictionsInfo restrictions;
};

[[nodiscard]] Member FromChannel(
		const MTPChannelParticipant &data,
		not_null<UserData*> user) {
	const auto parsed = Api::ChatParticipant(data, user);
	auto result = Member{
		.type = parsed.type(),
		.rank = parsed.rank(),
		.by = parsed.by(),
		.subscription = parsed.subscriptionDate(),
		.rights = parsed.rights().flags,
		.restrictions = parsed.restrictions(),
	};
	for (const auto date : {
		parsed.memberSince(),
		parsed.promotedSince(),
		parsed.restrictedSince(),
	}) {
		if (date) {
			result.date = date;
		}
	}
	return result;
}

[[nodiscard]] std::optional<Member> FromChat(
		const MTPChatFull &full,
		not_null<ChatData*> chat,
		not_null<UserData*> user) {
	if (full.type() != mtpc_chatFull) {
		return std::nullopt;
	}
	const auto &participants = full.c_chatFull().vparticipants();
	if (participants.type() != mtpc_chatParticipants) {
		return std::nullopt;
	}
	const auto &list = participants.c_chatParticipants().vparticipants().v;
	for (const auto &participant : list) {
		const auto id = participant.match([](const auto &data) {
			return UserId(data.vuser_id());
		});
		if (id != peerToUser(user->id)) {
			continue;
		}
		auto result = Member();
		participant.match([&](const MTPDchatParticipantCreator &data) {
			result.type = Type::Creator;
			result.rank = qs(data.vrank().value_or_empty());
		}, [&](const MTPDchatParticipantAdmin &data) {
			result.type = Type::Admin;
			result.rank = qs(data.vrank().value_or_empty());
			result.by = UserId(data.vinviter_id());
			result.date = data.vdate().v;
			result.rights = chat->defaultAdminRights(user).flags;
		}, [&](const MTPDchatParticipant &data) {
			result.rank = qs(data.vrank().value_or_empty());
			result.by = UserId(data.vinviter_id());
			result.date = data.vdate().v;
		});
		return result;
	}
	return Member{ .type = Type::Left };
}

[[nodiscard]] QString RoleText(Type type) {
	switch (type) {
	case Type::Creator: return tr::lng_member_info_owner(tr::now);
	case Type::Admin: return tr::lng_member_info_admin(tr::now);
	case Type::Member: return tr::lng_member_info_member(tr::now);
	case Type::Restricted: return tr::lng_member_info_restricted(tr::now);
	case Type::Left: return tr::lng_member_info_left(tr::now);
	case Type::Banned: return tr::lng_member_info_banned(tr::now);
	}
	Unexpected("Type in RoleText.");
}

[[nodiscard]] Menu::Details CollectDetails(
		not_null<PeerData*> peer,
		not_null<UserData*> user,
		const Member &member) {
	auto result = Menu::Details();
	result.addPeer(
		tr::lng_message_details_chat_name,
		tr::lng_message_details_chat_id,
		user);
	result.add(
		tr::lng_message_details_from_username,
		Menu::FormatDetailsUsername(user));
	result.add(tr::lng_member_info_role, RoleText(member.type));
	result.add(tr::lng_member_info_tag, member.rank);

	const auto restricted = (member.type == Type::Restricted)
		|| (member.type == Type::Banned);
	// Basic groups have only the date of joining, also for admins.
	const auto promoted = (member.type == Type::Admin) && peer->isChannel();
	if (member.date) {
		result.add(
			(restricted
				? tr::lng_member_info_restricted_date
				: promoted
				? tr::lng_member_info_promoted_date
				: tr::lng_message_details_joined),
			Menu::FormatDetailsDate(member.date));
	}
	const auto by = member.by
		? peer->owner().userLoaded(member.by)
		: nullptr;
	if (by) {
		result.add(
			(restricted
				? tr::lng_member_info_restricted_by
				: promoted
				? tr::lng_member_info_promoted_by
				: tr::lng_member_info_invited_by),
			by->name());
	}
	if (restricted) {
		result.add(
			tr::lng_rights_chat_banned_until_header,
			(ChannelData::IsRestrictedForever(member.restrictions.until)
				? tr::lng_rights_chat_banned_forever(tr::now)
				: Menu::FormatDetailsDate(member.restrictions.until)));
	}
	if (member.subscription) {
		result.add(
			tr::lng_member_info_subscription,
			Menu::FormatDetailsDate(member.subscription));
	}
	return result;
}

void AppendRight(
		TextWithEntities &text,
		const QString &label,
		bool allowed) {
	text.append('\n').append(QChar(allowed ? 0x2713 : 0x2717));
	text.append(' ').append(label);
}

[[nodiscard]] TextWithEntities RightsText(
		not_null<PeerData*> peer,
		not_null<UserData*> user,
		const Member &member) {
	const auto chat = peer->asChat();
	const auto channel = peer->asChannel();
	auto result = TextWithEntities();
	if (member.type == Type::Creator || member.type == Type::Admin) {
		const auto rights = (member.type == Type::Creator)
			? (member.rights | ~ChatAdminRights(ChatAdminRight::Anonymous))
			: member.rights;
		result.append(tr::bold(tr::lng_member_info_admin_rights(tr::now)));
		const auto labels = AdminRightLabels({
			.isGroup = !peer->isBroadcast(),
			.isForum = peer->isForum(),
			.isCommunity = (channel && channel->isCommunity()),
			.anyoneCanAddMembers = (chat
				? chat->anyoneCanAddMembers()
				: channel->anyoneCanAddMembers()),
			.isBot = user->isBot(),
		});
		for (const auto &label : labels) {
			AppendRight(result, label.label, (rights & label.flags) != 0);
		}
	} else if (!peer->isBroadcast()
		&& (member.type == Type::Member
			|| member.type == Type::Restricted)) {
		const auto restrictions = member.restrictions.flags
			| (chat
				? chat->defaultRestrictions()
				: channel->defaultRestrictions());
		result.append(tr::bold(tr::lng_member_info_permissions(tr::now)));
		const auto labels = RestrictionLabels({
			.isForum = peer->isForum(),
			.isUserSpecific = true,
		});
		for (const auto &label : labels) {
			AppendRight(result, label.label, !(restrictions & label.flags));
		}
	}
	return result;
}

[[nodiscard]] TextWithEntities ComposeText(
		not_null<PeerData*> peer,
		not_null<UserData*> user,
		const Member &member) {
	auto result = TextWithEntities();
	const auto details = CollectDetails(peer, user, member);
	for (const auto &detail : details.list()) {
		if (!result.empty()) {
			result.append('\n');
		}
		result.append(tr::bold(detail.label + ':')).append(' ');
		result.append(detail.value);
	}
	const auto rights = RightsText(peer, user, member);
	if (!rights.empty()) {
		result.append(u"\n\n"_q).append(rights);
	}
	return result;
}

} // namespace

void MemberInfoBox(
		not_null<Ui::GenericBox*> box,
		not_null<PeerData*> peer,
		not_null<UserData*> user) {
	const auto api = box->lifetime().make_state<MTP::Sender>(
		&peer->session().mtp());
	box->setTitle(tr::lng_context_member_info());
	box->setWidth(st::boxWideWidth);
	const auto label = box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		tr::lng_contacts_loading(tr::now),
		st::messageJsonLabel));
	label->setSelectable(true);
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });

	const auto show = [=](const Member &member) {
		const auto text = ComposeText(peer, user, member);
		label->setMarkedText(text);
		box->clearButtons();
		box->addButton(tr::lng_message_json_copy(), [=] {
			TextUtilities::SetClipboardText(
				TextForMimeData::Simple(text.text));
			box->uiShow()->showToast(tr::lng_text_copied(tr::now));
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	};
	const auto fail = [=] {
		label->setText(tr::lng_member_info_failed(tr::now));
	};
	if (const auto channel = peer->asChannel()) {
		api->request(MTPchannels_GetParticipant(
			channel->inputChannel(),
			user->input()
		)).done([=](const MTPchannels_ChannelParticipant &result) {
			const auto &data = result.data();
			peer->owner().processUsers(data.vusers());
			peer->owner().processChats(data.vchats());
			show(FromChannel(data.vparticipant(), user));
		}).fail([=](const MTP::Error &error) {
			if (error.type() == u"USER_NOT_PARTICIPANT"_q) {
				show({ .type = Type::Left });
			} else {
				fail();
			}
		}).send();
	} else if (const auto chat = peer->asChat()) {
		api->request(MTPmessages_GetFullChat(
			chat->inputChat()
		)).done([=](const MTPmessages_ChatFull &result) {
			const auto &data = result.data();
			peer->owner().processUsers(data.vusers());
			peer->owner().processChats(data.vchats());
			if (const auto member = FromChat(data.vfull_chat(), chat, user)) {
				show(*member);
			} else {
				fail();
			}
		}).fail(fail).send();
	}
}

void AddMemberInfoAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<PeerData*> peer,
		not_null<PeerData*> participant,
		std::shared_ptr<Ui::Show> show) {
	const auto user = participant->asUser();
	if (!user
		|| user->isInaccessible()
		|| (!peer->isChat() && !peer->isChannel())
		|| !Fork::Enabled(Fork::Option::MemberInfo)) {
		return;
	}
	menu->addAction(tr::lng_context_member_info(tr::now), [=] {
		show->show(Box(MemberInfoBox, peer, user));
	}, &st::menuIconAdmin);
}
