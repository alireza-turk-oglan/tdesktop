/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/message_json_box.h"

#include "data/data_channel.h"
#include "data/data_media_types.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mtproto/details/mtproto_dump_to_json.h"
#include "mtproto/details/mtproto_dump_to_text.h"
#include "mtproto/sender.h"
#include "ui/text/text_entity.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/labels.h"
#include "window/window_session_controller.h"
#include "scheme-dump_to_text.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"

namespace {

struct State {
	explicit State(not_null<Main::Session*> session) : api(&session->mtp()) {
	}

	MTP::Sender api;
	QString json;
};

[[nodiscard]] QString ToJson(const MTPMessage &message) {
	auto buffer = mtpBuffer();
	message.write(buffer);
	auto from = buffer.constData();
	auto dump = MTP::details::DumpToTextBuffer();
	return MTP::details::DumpToTextType(dump, from, from + buffer.size())
		? MTP::details::DumpTextToJson(QString::fromUtf8(dump.p, dump.size))
		: QString();
}

[[nodiscard]] QString FindJson(
		const MTPmessages_Messages &result,
		MsgId id) {
	return result.match([](const MTPDmessages_messagesNotModified &) {
		return QString();
	}, [&](const auto &data) {
		for (const auto &message : data.vmessages().v) {
			if (IdFromMessage(message) == id
				&& message.type() != mtpc_messageEmpty) {
				return ToJson(message);
			}
		}
		return QString();
	});
}

// The text layout drops spaces in the beginning of a line.
[[nodiscard]] QString KeepIndent(const QString &json) {
	auto result = json;
	auto indent = true;
	for (auto &ch : result) {
		if (ch == '\n') {
			indent = true;
		} else if (ch != ' ') {
			indent = false;
		} else if (indent) {
			ch = QChar::Nbsp;
		}
	}
	return result;
}

} // namespace

bool CanShowMessageJson(not_null<HistoryItem*> item) {
	const auto media = item->media();
	return item->isRegular()
		&& !item->forbidsForward()
		&& !item->forbidsSaving()
		&& item->history()->peer->allowsForwarding()
		&& (!media || !media->ttlSeconds())
		&& item->computeUnavailableReason().isEmpty();
}

void MessageJsonBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		FullMsgId itemId) {
	const auto session = &controller->session();
	const auto state = box->lifetime().make_state<State>(session);

	box->setTitle(rpl::single(u"JSON"_q));
	box->setWidth(st::boxWideWidth);
	const auto label = box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		tr::lng_contacts_loading(tr::now),
		st::messageJsonLabel));
	label->setSelectable(true);
	label->setBreakEverywhere(true);

	const auto done = [=](const MTPmessages_Messages &result) {
		state->json = FindJson(result, itemId.msg);
		if (state->json.isEmpty()) {
			label->setText(tr::lng_message_json_failed(tr::now));
			return;
		}
		label->setMarkedText(Ui::Text::Wrapped(
			{ KeepIndent(state->json) },
			EntityType::Code));
		box->clearButtons();
		box->addButton(tr::lng_message_json_copy(), [=] {
			TextUtilities::SetClipboardText(
				TextForMimeData::Simple(state->json));
			box->uiShow()->showToast(tr::lng_text_copied(tr::now));
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	};
	const auto fail = [=] {
		label->setText(tr::lng_message_json_failed(tr::now));
	};
	const auto ids = MTP_vector<MTPInputMessage>(
		1,
		MTP_inputMessageID(MTP_int(itemId.msg)));
	const auto peer = session->data().peer(itemId.peer);
	if (const auto channel = peer->asChannel()) {
		state->api.request(MTPchannels_GetMessages(
			channel->inputChannel(),
			ids
		)).done(done).fail(fail).send();
	} else {
		state->api.request(MTPmessages_GetMessages(
			ids
		)).done(done).fail(fail).send();
	}

	box->addButton(tr::lng_close(), [=] { box->closeBox(); });
}
