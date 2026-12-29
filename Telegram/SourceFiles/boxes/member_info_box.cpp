/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/member_info_box.h"

#include "api/api_chat_participants.h"
#include "boxes/message_json_box.h"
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

struct Info {
	explicit Info(not_null<Main::Session*> session) : api(&session->mtp()) {
	}

	MTP::Sender api;
	std::optional<Member> member; // Empty if the server doesn't show it.
	Menu::Details messages;
	std::vector<std::pair<QString, QString>> responses;
	bool loading = false;
};

template <typename Object>
[[nodiscard]] QString ToJson(const Object &object) {
	auto buffer = mtpBuffer();
	object.write(buffer);
	return ApiObjectJson(buffer);
}

[[nodiscard]] QString ErrorJson(const MTP::Error &error) {
	return u"{\n    \"error_code\": %1,\n    \"error_message\": \"%2\"\n}"_q
		.arg(error.code())
		.arg(error.type());
}

// All the responses in one object, by the names of the requests.
[[nodiscard]] QString JoinResponses(not_null<const Info*> info) {
	auto parts = QStringList();
	for (const auto &[name, json] : info->responses) {
		if (!json.isEmpty()) {
			auto nested = json;
			nested.replace('\n', u"\n    "_q);
			parts.push_back(u"    \""_q + name + u"\": "_q + nested);
		}
	}
	return parts.isEmpty()
		? QString()
		: (u"{\n"_q + parts.join(u",\n"_q) + u"\n}"_q);
}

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
		not_null<UserData*> user,
		QString &json) {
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
		json = ToJson(participant);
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

void AppendDetails(TextWithEntities &text, const Menu::Details &details) {
	for (const auto &detail : details.list()) {
		if (!text.empty()) {
			text.append('\n');
		}
		text.append(tr::bold(detail.label + ':')).append(' ');
		text.append(detail.value);
	}
}

[[nodiscard]] TextWithEntities ComposeText(
		not_null<PeerData*> peer,
		not_null<UserData*> user,
		not_null<const Info*> info) {
	auto result = TextWithEntities();
	if (info->member) {
		AppendDetails(result, CollectDetails(peer, user, *info->member));
	} else {
		result.append(tr::lng_member_info_failed(tr::now));
	}
	if (info->loading || !info->messages.list().empty()) {
		result.append(u"\n\n"_q);
		result.append(tr::bold(tr::lng_member_info_messages(tr::now)));
		if (info->loading) {
			result.append('\n').append(tr::lng_contacts_loading(tr::now));
		} else {
			AppendDetails(result, info->messages);
		}
	}
	const auto rights = info->member
		? RightsText(peer, user, *info->member)
		: TextWithEntities();
	if (!rights.empty()) {
		result.append(u"\n\n"_q).append(rights);
	}
	return result;
}

using Filter = MTPMessagesFilter;
using Parsed = Fn<void(int count, TimeId date)>;

// Gets the count of the messages and the date of the first received one.
void Search(
		not_null<Info*> info,
		not_null<PeerData*> peer,
		not_null<UserData*> user,
		const Filter &filter,
		const QString &name,
		bool oldest,
		Parsed done) {
	const auto key = u"messages.search (%1)"_q.arg(name);
	using Flag = MTPmessages_Search::Flag;
	info->api.request(MTPmessages_Search(
		MTP_flags(Flag::f_from_id),
		peer->input(),
		MTP_string(),
		user->input(),
		MTPInputPeer(), // saved_peer_id
		MTPVector<MTPReaction>(), // saved_reaction
		MTPint(), // top_msg_id
		filter,
		MTP_int(0), // min_date
		MTP_int(0), // max_date
		MTP_int(oldest ? 1 : 0), // offset_id
		MTP_int(oldest ? -1 : 0), // add_offset
		MTP_int(1), // limit
		MTP_int(0), // max_id
		MTP_int(0), // min_id
		MTP_long(0) // hash
	)).done([=](const MTPmessages_Messages &result) {
		info->responses.emplace_back(key, ToJson(result));
		result.match([&](const MTPDmessages_messagesNotModified &) {
			done(0, 0);
		}, [&](const auto &data) {
			const auto &list = data.vmessages().v;
			const auto date = list.isEmpty() ? 0 : DateFromMessage(list[0]);
			if constexpr (MTPDmessages_messages::Is<decltype(data)>()) {
				done(list.size(), date);
			} else {
				done(data.vcount().v, date);
			}
		});
	}).fail([=](const MTP::Error &error) {
		info->responses.emplace_back(key, ErrorJson(error));
		done(0, 0);
	}).send();
}

// One by one, to not get a flood error.
void RequestCounts(
		not_null<Info*> info,
		not_null<PeerData*> peer,
		not_null<UserData*> user,
		int index,
		Fn<void()> done) {
	struct Row {
		Filter filter;
		QString name;
		tr::phrase<> label;
	};
	const auto rows = std::array{
		Row{
			MTP_inputMessagesFilterPhotos(),
			u"photos"_q,
			tr::lng_member_info_photos,
		},
		Row{
			MTP_inputMessagesFilterVideo(),
			u"videos"_q,
			tr::lng_member_info_videos,
		},
		Row{
			MTP_inputMessagesFilterGif(),
			u"gifs"_q,
			tr::lng_member_info_gifs,
		},
		Row{
			MTP_inputMessagesFilterVoice(),
			u"voice"_q,
			tr::lng_member_info_voices,
		},
		Row{
			MTP_inputMessagesFilterRoundVideo(),
			u"round videos"_q,
			tr::lng_member_info_rounds,
		},
		Row{
			MTP_inputMessagesFilterMusic(),
			u"music"_q,
			tr::lng_member_info_music,
		},
		Row{
			MTP_inputMessagesFilterDocument(),
			u"files"_q,
			tr::lng_member_info_files,
		},
		Row{
			MTP_inputMessagesFilterUrl(),
			u"links"_q,
			tr::lng_member_info_links,
		},
	};
	if (index == int(rows.size())) {
		done();
		return;
	}
	const auto &row = rows[index];
	const auto label = row.label;
	const auto parsed = [=](int count, TimeId) {
		info->messages.addCount(label, count);
		RequestCounts(info, peer, user, index + 1, done);
	};
	Search(info, peer, user, row.filter, row.name, false, parsed);
}

void RequestMessages(
		not_null<Info*> info,
		not_null<PeerData*> peer,
		not_null<UserData*> user,
		Fn<void()> done) {
	const auto empty = MTP_inputMessagesFilterEmpty();
	const auto total = [=](int count, TimeId last) {
		if (!count) {
			done();
			return;
		}
		info->messages.addCount(tr::lng_member_info_total, count);
		const auto parsed = [=](int, TimeId first) {
			if (first) {
				info->messages.add(
					tr::lng_member_info_first,
					Menu::FormatDetailsDate(first));
			}
			if (last) {
				info->messages.add(
					tr::lng_member_info_last,
					Menu::FormatDetailsDate(last));
			}
			RequestCounts(info, peer, user, 0, done);
		};
		Search(info, peer, user, empty, u"first"_q, true, parsed);
	};
	Search(info, peer, user, empty, u"all"_q, false, total);
}

void RequestUser(
		not_null<Info*> info,
		not_null<UserData*> user,
		Fn<void()> done) {
	const auto finish = [=](const QString &json) {
		info->responses.emplace_back(u"users.getFullUser"_q, json);
		done();
	};
	info->api.request(MTPusers_GetFullUser(
		user->inputUser()
	)).done([=](const MTPusers_UserFull &result) {
		finish(ToJson(result));
	}).fail([=](const MTP::Error &error) {
		finish(ErrorJson(error));
	}).send();
}

} // namespace

void MemberInfoBox(
		not_null<Ui::GenericBox*> box,
		not_null<PeerData*> peer,
		not_null<UserData*> user) {
	const auto info = box->lifetime().make_state<Info>(&peer->session());
	box->setTitle(tr::lng_context_member_info());
	box->setWidth(st::boxWideWidth);
	const auto label = box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		tr::lng_contacts_loading(tr::now),
		st::messageJsonLabel));
	label->setSelectable(true);
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });

	const auto refresh = [=] {
		label->setMarkedText(ComposeText(peer, user, info));
	};
	const auto finish = [=] {
		info->loading = false;
		refresh();
		const auto json = JoinResponses(info);
		if (!json.isEmpty()) {
			box->addLeftButton(tr::lng_member_info_json(), [=] {
				box->uiShow()->show(Box(JsonBox, &peer->session(), json));
			});
		}
	};
	const auto show = [=](std::optional<Member> member, const QString &json) {
		info->member = std::move(member);
		info->loading = !peer->isBroadcast();
		info->responses.emplace_back((peer->isChannel()
			? u"channels.getParticipant"_q
			: u"messages.getFullChat (participant)"_q), json);
		refresh();
		box->clearButtons();
		box->addButton(tr::lng_message_json_copy(), [=] {
			TextUtilities::SetClipboardText(
				TextForMimeData::Simple(ComposeText(peer, user, info).text));
			box->uiShow()->showToast(tr::lng_text_copied(tr::now));
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
		RequestUser(info, user, [=] {
			if (info->loading) {
				RequestMessages(info, peer, user, finish);
			} else {
				finish();
			}
		});
	};
	const auto fail = [=](const MTP::Error &error) {
		const auto left = (error.type() == u"USER_NOT_PARTICIPANT"_q);
		show(
			left ? Member{ .type = Type::Left } : std::optional<Member>(),
			ErrorJson(error));
	};
	if (const auto channel = peer->asChannel()) {
		info->api.request(MTPchannels_GetParticipant(
			channel->inputChannel(),
			user->input()
		)).done([=](const MTPchannels_ChannelParticipant &result) {
			const auto &data = result.data();
			peer->owner().processUsers(data.vusers());
			peer->owner().processChats(data.vchats());
			show(FromChannel(data.vparticipant(), user), ToJson(result));
		}).fail(fail).send();
	} else if (const auto chat = peer->asChat()) {
		info->api.request(MTPmessages_GetFullChat(
			chat->inputChat()
		)).done([=](const MTPmessages_ChatFull &result) {
			const auto &data = result.data();
			peer->owner().processUsers(data.vusers());
			peer->owner().processChats(data.vchats());
			auto json = QString();
			auto member = FromChat(data.vfull_chat(), chat, user, json);
			show(std::move(member), json);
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
