/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/find_by_id_box.h"

#include "api/api_peer_search.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mtproto/sender.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_widgets.h"

namespace {

struct State {
	explicit State(not_null<Main::Session*> session) : api(&session->mtp()) {
	}

	MTP::Sender api;
	mtpRequestId requestId = 0;
	rpl::variable<QString> text;
};

[[nodiscard]] PeerData *FindById(
		not_null<Main::Session*> session,
		const std::vector<PeerId> &ids) {
	for (const auto id : ids) {
		if (const auto peer = session->data().peerLoaded(id)) {
			return peer;
		}
	}
	return nullptr;
}

} // namespace

void FindByIdBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller) {
	const auto session = &controller->session();
	const auto state = box->lifetime().make_state<State>(session);
	state->text = tr::lng_find_by_id_about(tr::now);

	box->setTitle(tr::lng_find_by_id());
	const auto field = box->addRow(object_ptr<Ui::InputField>(
		box,
		st::defaultInputField,
		tr::lng_find_by_id_placeholder()));
	const auto label = box->addRow(
		object_ptr<Ui::FlatLabel>(
			box,
			state->text.value(),
			st::boxDividerLabel),
		st::findByIdLabelMargin);

	const auto showError = [=](const QString &text) {
		label->setTextColorOverride(st::boxTextFgError->c);
		state->text = text;
		field->showError();
	};
	const auto open = [=](not_null<PeerData*> peer) {
		const auto window = controller; // The box destroys this lambda.
		box->closeBox();
		window->showPeerInfo(peer);
	};
	const auto requestByPhone = [=](const QString &phone) {
		state->requestId = state->api.request(MTPcontacts_ResolvePhone(
			MTP_string(phone)
		)).done([=](const MTPcontacts_ResolvedPeer &result) {
			state->requestId = 0;
			const auto &data = result.data();
			session->data().processUsers(data.vusers());
			session->data().processChats(data.vchats());
			const auto id = peerFromMTP(data.vpeer());
			if (const auto peer = session->data().peerLoaded(id)) {
				open(peer);
			} else {
				showError(tr::lng_find_by_id_no_phone(tr::now));
			}
		}).fail([=](const MTP::Error &error) {
			state->requestId = 0;
			showError(MTP::IsFloodError(error)
				? tr::lng_flood_error(tr::now)
				: (error.type() == u"PHONE_NOT_OCCUPIED"_q)
				? tr::lng_find_by_id_no_phone(tr::now)
				: error.type());
		}).handleFloodErrors().send();
	};
	const auto submit = [=] {
		if (state->requestId) {
			return;
		}
		const auto query = field->getLastText().trimmed();
		const auto ids = Api::PeerIdsFromQuery(query);
		const auto phone = Api::PhoneFromQuery(
			query,
			session->user()->phone());
		if (const auto peer = FindById(session, ids)) {
			open(peer);
		} else if (const auto user = phone.isEmpty()
			? nullptr
			: session->data().userByPhone(phone)) {
			open(user);
		} else if (!ids.empty()) {
			showError(tr::lng_find_by_id_unknown(tr::now));
		} else if (!phone.isEmpty()) {
			requestByPhone(phone);
		} else {
			showError(tr::lng_find_by_id_bad(tr::now));
		}
	};

	field->changes() | rpl::on_next([=] {
		state->api.request(base::take(state->requestId)).cancel();
		label->setTextColorOverride(std::nullopt);
		state->text = tr::lng_find_by_id_about(tr::now);
	}, field->lifetime());
	field->submits() | rpl::on_next(submit, field->lifetime());

	box->setFocusCallback([=] { field->setFocusFast(); });
	box->addButton(tr::lng_find_by_id_find(), submit);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}
