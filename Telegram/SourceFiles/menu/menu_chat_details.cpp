/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_chat_details.h"

#include "base/unixtime.h"
#include "boxes/message_json_box.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_session.h"
#include "main/main_session.h"
#include "menu/menu_details_list.h"
#include "menu/menu_submenu_placement.h"
#include "mtproto/sender.h"
#include "ui/text/format_values.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_chat.h"
#include "styles/style_menu_icons.h"

namespace Menu {
namespace {

// Requested only for these menus.
struct Requested {
	explicit Requested(not_null<Main::Session*> session)
	: api(&session->mtp()) {
	}

	MTP::Sender api;
	int online = 0;
	TimeId created = 0;
};

[[nodiscard]] QString FormatChatType(not_null<PeerData*> peer) {
	const auto channel = peer->asChannel();
	return !channel
		? tr::lng_message_details_basic_group(tr::now)
		: channel->isMegagroup()
		? (channel->isPublic()
			? tr::lng_message_details_public_group(tr::now)
			: tr::lng_message_details_private_group(tr::now))
		: (channel->isPublic()
			? tr::lng_message_details_public_channel(tr::now)
			: tr::lng_message_details_private_channel(tr::now));
}

[[nodiscard]] Details CollectSettings(not_null<PeerData*> peer) {
	auto result = Details();
	const auto channel = peer->asChannel();
	if (!channel) {
		const auto chat = peer->asChat();
		result.add(
			tr::lng_chat_details_protected,
			FormatDetailsYesNo(chat->flags() & ChatDataFlag::NoForwards));
		return result;
	}
	const auto flags = channel->flags();
	const auto add = [&](const tr::phrase<> &label, ChannelDataFlag flag) {
		result.add(label, FormatDetailsYesNo(flags & flag));
	};
	add(tr::lng_chat_details_protected, ChannelDataFlag::NoForwards);
	add(tr::lng_chat_details_join_requests, ChannelDataFlag::RequestToJoin);
	if (channel->isMegagroup()) {
		result.add(
			tr::lng_message_details_slowmode,
			(channel->slowmodeSeconds() > 0
				? Ui::FormatDurationWords(channel->slowmodeSeconds())
				: FormatDetailsYesNo(false)));
		if (channel->wasFullUpdated()) {
			add(
				tr::lng_chat_details_hidden_members,
				ChannelDataFlag::ParticipantsHidden);
			add(
				tr::lng_chat_details_hidden_history,
				ChannelDataFlag::PreHistoryHidden);
			add(tr::lng_chat_details_antispam, ChannelDataFlag::AntiSpam);
		}
		add(tr::lng_chat_details_topics, ChannelDataFlag::Forum);
	} else {
		add(tr::lng_chat_details_signatures, ChannelDataFlag::Signatures);
	}
	result.addCount(
		tr::lng_chat_details_paid_messages,
		channel->starsPerMessage());
	return result;
}

void RequestCreated(
		not_null<Requested*> state,
		not_null<ChannelData*> channel,
		Fn<void()> done) {
	state->api.request(MTPchannels_GetMessages(
		channel->inputChannel(),
		MTP_vector<MTPInputMessage>(1, MTP_inputMessageID(MTP_int(1)))
	)).done([=](const MTPmessages_Messages &result) {
		result.match([](const MTPDmessages_messagesNotModified &) {
		}, [&](const auto &data) {
			for (const auto &message : data.vmessages().v) {
				if (message.type() == mtpc_messageService
					&& (message.c_messageService().vaction().type()
						== mtpc_messageActionChannelCreate)) {
					state->created = message.c_messageService().vdate().v;
					done();
				}
			}
		});
	}).send();
}

} // namespace

Details CollectChatDetails(not_null<PeerData*> peer) {
	auto result = Details();
	const auto channel = peer->asChannel();
	result.addPeer(
		tr::lng_message_details_chat_name,
		tr::lng_message_details_chat_id,
		peer);
	const auto username = peer->username();
	result.add(tr::lng_message_details_from_username, (channel
		? FormatDetailsUsernames(peer, channel->usernames())
		: FormatDetailsUsername(peer)));
	if (!username.isEmpty()) {
		result.add(
			tr::lng_message_details_chat_link,
			peer->session().createInternalLinkFull(username));
	}
	result.add(tr::lng_message_details_chat_type, FormatChatType(peer));
	if (const auto chat = peer->asChat()) {
		result.addCount(tr::lng_message_details_members, chat->count);
		if (chat->date > 0) {
			result.add(
				tr::lng_message_details_created,
				FormatDetailsDate(chat->date));
		}
	} else if (channel) {
		if (channel->membersCountKnown()) {
			result.addCount(
				tr::lng_message_details_members,
				channel->membersCount());
		}
		if (channel->wasFullUpdated() && channel->hasAdminRights()) {
			result.addCount(
				tr::lng_message_details_admins,
				channel->adminsCount());
			result.addCount(
				tr::lng_chat_details_restricted,
				channel->restrictedCount());
			result.addCount(
				tr::lng_chat_details_banned,
				channel->kickedCount());
		}
		if (const auto linked = channel->discussionLink()) {
			result.add(tr::lng_message_details_linked, linked->name());
		}
		// For a member the server sends the date of joining here.
		if (channel->date > 0) {
			result.add(
				((channel->amIn() && !channel->amCreator())
					? tr::lng_message_details_joined
					: tr::lng_message_details_created),
				FormatDetailsDate(channel->date));
		}
		result.addCount(
			tr::lng_chat_details_boost_level,
			channel->levelHint());
		result.addCount(
			tr::lng_account_details_gifts,
			channel->peerGiftsCount());
	}
	result.addYes(tr::lng_account_details_verified, peer->isVerified());
	result.addYes(tr::lng_account_details_scam, peer->isScam());
	result.addYes(tr::lng_account_details_fake, peer->isFake());
	result.add(
		tr::lng_account_details_restriction,
		peer->computeUnavailableReason());
	result.add(
		tr::lng_account_details_photo_dc,
		FormatDetailsPhotoDc(peer));
	result.add(tr::lng_message_details_about, peer->about());
	return result;
}

void FillChatDetails(
		not_null<Ui::PopupMenu*> menu,
		not_null<PeerData*> peer,
		not_null<Window::SessionController*> controller) {
	const auto addSection = [&](
			const QString &title,
			const style::icon &icon) {
		return menu->ensureSubmenu(
			menu->addAction(title, Fn<void()>(), &icon),
			st::messageDetailsMenu);
	};
	const auto general = addSection(
		tr::lng_chat_details_general(tr::now),
		st::menuIconInfo);
	const auto state = general->lifetime().make_state<Requested>(
		&peer->session());
	const auto collect = [=] {
		auto result = CollectChatDetails(peer);
		result.addCount(tr::lng_chat_details_online, state->online);
		const auto channel = peer->asChannel();
		if (state->created && channel->amIn() && !channel->amCreator()) {
			result.add(
				tr::lng_message_details_created,
				FormatDetailsDate(state->created));
		}
		return result;
	};
	const auto refresh = [=] {
		// Not under the mouse of the user.
		if (general->isHidden()) {
			general->clearActions();
			FillDetailsSubmenu(general, collect(), controller);
		}
	};
	FillDetailsSubmenu(general, peer, collect, controller);
	FillDetailsSubmenu(
		addSection(
			tr::lng_chat_details_settings(tr::now),
			st::menuIconManage),
		peer,
		[=] { return CollectSettings(peer); },
		controller);
	menu->addSeparator();
	menu->addAction(tr::lng_message_details_json(tr::now), [=] {
		controller->show(Box(ChatJsonBox, peer));
	}, &st::menuIconFile);
	KeepSubmenusAside(menu);

	peer->updateFull();
	const auto channel = peer->asChannel();
	if (channel && channel->isMegagroup()) {
		state->api.request(MTPmessages_GetOnlines(
			peer->input()
		)).done([=](const MTPChatOnlines &result) {
			state->online = result.data().vonlines().v;
			refresh();
		}).send();
	}
	if (channel && channel->amIn()) {
		RequestCreated(state, channel, refresh);
	}
}

} // namespace Menu
