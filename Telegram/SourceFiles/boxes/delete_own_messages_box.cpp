/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/delete_own_messages_box.h"

#include "apiwrap.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mtproto/sender.h"
#include "ui/widgets/labels.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"

namespace {

constexpr auto kPerPage = 100; // The most that one delete request accepts.

struct State {
	explicit State(not_null<PeerData*> peer) : api(&peer->session().mtp()) {
		peers.push_back(peer);
		if (const auto from = peer->migrateFrom()) {
			peers.push_back(from);
		}
	}

	MTP::Sender api;
	std::vector<not_null<PeerData*>> peers;
	int peerIndex = 0;
	MsgId offsetId = 0;
	int total = 0;
	int deleted = 0;
	rpl::variable<QString> text;
};

[[nodiscard]] MTPmessages_Search SearchOwn(
		not_null<PeerData*> peer,
		MsgId offsetId,
		int limit) {
	return MTPmessages_Search(
		MTP_flags(MTPmessages_Search::Flag::f_from_id),
		peer->input(),
		MTP_string(),
		MTP_inputPeerSelf(),
		MTPInputPeer(), // saved_peer_id
		MTPVector<MTPReaction>(), // saved_reaction
		MTPint(), // top_msg_id
		MTP_inputMessagesFilterEmpty(),
		MTP_int(0), // min_date
		MTP_int(0), // max_date
		MTP_int(offsetId.bare),
		MTP_int(0), // add_offset
		MTP_int(limit),
		MTP_int(0), // max_id
		MTP_int(0), // min_id
		MTP_long(0)); // hash
}

[[nodiscard]] int FoundCount(const MTPmessages_Messages &result) {
	return result.match([](const MTPDmessages_messagesNotModified &) {
		return 0;
	}, [](const MTPDmessages_messages &data) {
		return int(data.vmessages().v.size());
	}, [](const auto &data) {
		return data.vcount().v;
	});
}

struct FoundPage {
	QVector<MTPint> ids;
	MsgId lastId = 0;
};

[[nodiscard]] FoundPage ParsePage(
		const MTPmessages_Messages &result,
		PeerId selfId) {
	auto page = FoundPage();
	result.match([](const MTPDmessages_messagesNotModified &) {
	}, [&](const auto &data) {
		for (const auto &message : data.vmessages().v) {
			const auto id = IdFromMessage(message);
			if (!page.lastId || id < page.lastId) {
				page.lastId = id;
			}
			message.match([&](const MTPDmessage &data) {
				const auto from = data.vfrom_id();
				if (from && peerFromMTP(*from) == selfId) {
					page.ids.push_back(MTP_int(id));
				}
			}, [](const auto &) {
			});
		}
	});
	return page;
}

void ShowFinished(
		not_null<Ui::GenericBox*> box,
		not_null<State*> state,
		const QString &error = QString()) {
	const auto done = tr::lng_own_messages_deleted(
		tr::now,
		lt_count,
		state->deleted);
	state->text = error.isEmpty()
		? done
		: (tr::lng_own_messages_failed(tr::now, lt_error, error)
			+ '\n'
			+ done);
	box->clearButtons();
	box->addButton(tr::lng_box_ok(), [=] { box->closeBox(); });
}

void DeleteNext(not_null<Ui::GenericBox*> box, not_null<State*> state) {
	if (state->peerIndex == int(state->peers.size())) {
		ShowFinished(box, state);
		return;
	}
	const auto peer = state->peers[state->peerIndex];
	const auto fail = [=](const MTP::Error &error) {
		ShowFinished(box, state, error.type());
	};
	const auto deleteDone = [=](const MTPmessages_AffectedMessages &result) {
		state->deleted += result.data().vpts_count().v;
		state->text = tr::lng_own_messages_progress(
			tr::now,
			lt_ready,
			QString::number(state->deleted),
			lt_total,
			QString::number(std::max(state->total, state->deleted)));
		DeleteNext(box, state);
	};
	const auto deletePage = [=](const QVector<MTPint> &ids) {
		// The changes are applied by the session, even without the box.
		const auto session = &peer->session();
		const auto weak = base::make_weak(box);
		const auto done = [=](const MTPmessages_AffectedMessages &result) {
			session->api().applyAffectedMessages(peer, result);
			if (peer->isChannel()) {
				session->data().processMessagesDeleted(peer->id, ids);
			} else {
				session->data().processNonChannelMessagesDeleted(ids);
			}
			if (weak) {
				deleteDone(result);
			}
		};
		const auto guardedFail = crl::guard(box, fail);
		if (const auto channel = peer->asChannel()) {
			session->api().request(MTPchannels_DeleteMessages(
				channel->inputChannel(),
				MTP_vector<MTPint>(ids)
			)).done(done).fail(guardedFail).send();
		} else {
			using Flag = MTPmessages_DeleteMessages::Flag;
			session->api().request(MTPmessages_DeleteMessages(
				MTP_flags(Flag::f_revoke),
				MTP_vector<MTPint>(ids)
			)).done(done).fail(guardedFail).send();
		}
	};
	state->api.request(SearchOwn(
		peer,
		state->offsetId,
		kPerPage
	)).done([=](const MTPmessages_Messages &result) {
		const auto page = ParsePage(result, peer->session().userPeerId());
		state->offsetId = page.lastId;
		if (!page.lastId) {
			++state->peerIndex;
			DeleteNext(box, state);
		} else if (page.ids.isEmpty()) {
			DeleteNext(box, state);
		} else {
			deletePage(page.ids);
		}
	}).fail(fail).send();
}

void ShowConfirm(
		not_null<Ui::GenericBox*> box,
		not_null<PeerData*> peer,
		not_null<State*> state) {
	if (!state->total) {
		state->text = tr::lng_own_messages_none(tr::now);
		box->clearButtons();
		box->addButton(tr::lng_box_ok(), [=] { box->closeBox(); });
		return;
	}
	state->text = tr::lng_own_messages_sure(
		tr::now,
		lt_count,
		state->total,
		lt_group,
		peer->name());
	box->clearButtons();
	box->addButton(tr::lng_box_delete(), [=] {
		state->text = tr::lng_own_messages_progress(
			tr::now,
			lt_ready,
			QString::number(0),
			lt_total,
			QString::number(state->total));
		box->clearButtons();
		box->addButton(tr::lng_own_messages_stop(), [=] { box->closeBox(); });
		DeleteNext(box, state);
	}, st::attentionBoxButton);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}

void CountNext(
		not_null<Ui::GenericBox*> box,
		not_null<PeerData*> peer,
		not_null<State*> state,
		int index) {
	if (index == int(state->peers.size())) {
		ShowConfirm(box, peer, state);
		return;
	}
	state->api.request(SearchOwn(
		state->peers[index],
		0,
		1
	)).done([=](const MTPmessages_Messages &result) {
		state->total += FoundCount(result);
		CountNext(box, peer, state, index + 1);
	}).fail([=](const MTP::Error &error) {
		ShowFinished(box, state, error.type());
	}).send();
}

} // namespace

bool CanDeleteOwnMessages(not_null<PeerData*> peer) {
	if (const auto chat = peer->asChat()) {
		return chat->amIn();
	}
	const auto channel = peer->asMegagroup();
	return channel && channel->amIn() && !channel->isMonoforum();
}

void DeleteOwnMessagesBox(
		not_null<Ui::GenericBox*> box,
		not_null<PeerData*> peer) {
	const auto state = box->lifetime().make_state<State>(peer);
	state->text = tr::lng_own_messages_counting(tr::now);

	box->setTitle(tr::lng_own_messages_delete());
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		state->text.value(),
		st::boxLabel));
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });

	CountNext(box, peer, state, 0);
}
