/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/message_json_box.h"

#include "base/event_filter.h"
#include "data/data_channel.h"
#include "data/data_message_api_fields.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_saving.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mtproto/details/mtproto_dump_to_json.h"
#include "mtproto/details/mtproto_dump_to_text.h"
#include "mtproto/sender.h"
#include "ui/text/text_entity.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/ui_utility.h"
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
	int width = 0;
};

[[nodiscard]] QString ToJson(const MTPMessage &message) {
	auto buffer = mtpBuffer();
	message.write(buffer);
	auto from = buffer.constData();
	auto dump = MTP::details::DumpToTextBuffer();
	dump.fullBytes = true;
	return MTP::details::DumpToTextType(dump, from, from + buffer.size())
		? MTP::details::DumpTextToJson(QString::fromUtf8(dump.p, dump.size))
		: QString();
}

[[nodiscard]] QString FindJson(
		const MTPmessages_Messages &result,
		MsgId id,
		Fn<QString(const MTPMessage&)> convert) {
	return result.match([](const MTPDmessages_messagesNotModified &) {
		return QString();
	}, [&](const auto &data) {
		for (const auto &message : data.vmessages().v) {
			if (IdFromMessage(message) == id
				&& message.type() != mtpc_messageEmpty) {
				return convert(message);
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

// Kept while the app is running.
[[nodiscard]] int &LastWidth() {
	static auto result = 0;
	return result;
}

[[nodiscard]] int LimitWidth(not_null<QWidget*> outer, int width) {
	const auto min = st::boxWideWidth;
	const auto max = outer->width() - 2 * st::messageJsonOuterSkip;
	return std::clamp(width, min, std::max(min, max));
}

void ApplyWidth(not_null<Ui::GenericBox*> box, int width) {
	const auto layer = box->parentWidget();
	const auto outer = layer ? layer->parentWidget() : nullptr;
	if (!outer) {
		return;
	}
	const auto now = LimitWidth(outer, width);
	if (now != box->width()) {
		const auto content = static_cast<Ui::RpWidget*>(
			box->verticalLayout()->parentWidget());
		box->setWidth(now);
		content->resizeToWidth(now);
		box->getDelegate()->setDimensions(now, content->height(), true);
	}
	layer->move((outer->width() - layer->width()) / 2, layer->y());
	outer->update();
}

// The box stays in the center, so both of its sides move.
void SetupResize(not_null<Ui::GenericBox*> box, not_null<State*> state) {
	const auto layer = box->parentWidget();
	const auto outer = layer ? layer->parentWidget() : nullptr;
	if (!outer) {
		return;
	}
	box->setWidth(LimitWidth(outer, state->width));
	const auto create = [&](bool right) {
		const auto side = Ui::CreateChild<Ui::RpWidget>(box.get());
		side->setCursor(style::cur_sizehor);
		side->show();
		box->sizeValue() | rpl::on_next([=](QSize size) {
			const auto width = st::messageJsonResizeWidth;
			side->setGeometry(
				right ? (size.width() - width) : 0,
				0,
				width,
				size.height());
			side->raise();
		}, side->lifetime());
		side->events() | rpl::on_next([=](not_null<QEvent*> e) {
			if (e->type() != QEvent::MouseMove) {
				return;
			}
			const auto mouse = static_cast<QMouseEvent*>(e.get());
			if (mouse->buttons() & Qt::LeftButton) {
				const auto x = outer->mapFromGlobal(
					mouse->globalPosition().toPoint()).x();
				state->width = 2 * std::abs(x - outer->width() / 2);
				LastWidth() = state->width;
				ApplyWidth(box, state->width);
			}
		}, side->lifetime());
		return side;
	};
	const auto left = create(false);
	const auto right = create(true);
	box->showFinishes() | rpl::on_next([=] {
		left->raise();
		right->raise();
		ApplyWidth(box, state->width);
	}, box->lifetime());

	base::install_event_filter(box, outer, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Resize) {
			crl::on_main(box, [=] { ApplyWidth(box, state->width); });
		}
		return base::EventFilterResult::Continue;
	});
}

} // namespace

bool CanShowMessageJson(not_null<HistoryItem*> item) {
	return AllowsContentSaving(item)
		&& item->computeUnavailableReason().isEmpty();
}

void MessageJsonBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		FullMsgId itemId,
		MessageJsonType type) {
	const auto session = &controller->session();
	const auto state = box->lifetime().make_state<State>(session);

	const auto bot = (type == MessageJsonType::BotApi);
	state->width = LastWidth();
	box->setTitle(bot
		? tr::lng_message_details_bot_json()
		: tr::lng_message_details_json());
	box->setWidth(st::boxWideWidth);
	if (bot) {
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			tr::lng_message_json_bot_about(tr::now),
			st::messageJsonAbout));
		box->addSkip(st::messageJsonAboutSkip);
	}
	const auto label = box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		tr::lng_contacts_loading(tr::now),
		st::messageJsonLabel));
	label->setSelectable(true);
	label->setBreakEverywhere(true);

	SetupResize(box, state);

	const auto convert = [=](const MTPMessage &message) {
		if (!bot) {
			return ToJson(message);
		}
		const auto item = session->data().message(itemId);
		return item ? Data::BotApiJson(item, message) : QString();
	};
	const auto done = [=](const MTPmessages_Messages &result) {
		state->json = FindJson(result, itemId.msg, convert);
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
