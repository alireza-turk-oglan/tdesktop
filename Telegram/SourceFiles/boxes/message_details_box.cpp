/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/message_details_box.h"

#include "base/unixtime.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_peer.h"
#include "data/data_peer_values.h"
#include "data/data_photo.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "lang/lang_jalali.h"
#include "lang/lang_keys.h"
#include "lang/lang_tag.h"
#include "ui/controls/table_rows.h"
#include "ui/text/format_values.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/table_layout.h"
#include "styles/style_giveaway.h"
#include "styles/style_layers.h"

namespace {

[[nodiscard]] QString FormatDate(TimeId date) {
	const auto parsed = base::unixtime::parse(date);
	return langDateShort(parsed.date())
		+ ' '
		+ parsed.time().toString(u"HH:mm:ss"_q);
}

[[nodiscard]] QString FormatPeer(not_null<PeerData*> peer) {
	return peer->name() + '\n' + Data::BotApiPeerId(peer);
}

[[nodiscard]] QString FormatResolution(QSize size) {
	return QString::number(size.width())
		+ QChar(0xD7)
		+ QString::number(size.height());
}

// The average of the whole file, as the server doesn't provide the exact one.
[[nodiscard]] QString FormatBitrate(int64 bytes, crl::time duration) {
	const auto kbps = bytes * 8 / duration;
	return (kbps >= 1000)
		? tr::lng_message_details_mbps(
			tr::now,
			lt_value,
			QString::number(kbps / 1000., 'f', 1))
		: tr::lng_message_details_kbps(
			tr::now,
			lt_value,
			QString::number(kbps));
}

} // namespace

void MessageDetailsBox(
		not_null<Ui::GenericBox*> box,
		not_null<HistoryItem*> item) {
	box->setTitle(tr::lng_message_details_title());
	box->setWidth(st::boxWideWidth);

	const auto table = box->addRow(
		object_ptr<Ui::TableLayout>(box, st::giveawayGiftCodeTable),
		st::giveawayGiftCodeTableMargin);
	const auto add = [&](rpl::producer<QString> label, const QString &value) {
		if (!value.isEmpty()) {
			Ui::AddTableRow(
				table,
				std::move(label),
				rpl::single(tr::marked(value))
			)->setSelectable(true);
		}
	};
	const auto addCount = [&](rpl::producer<QString> label, int count) {
		if (count > 0) {
			add(std::move(label), Lang::FormatCountDecimal(count));
		}
	};

	add(tr::lng_message_details_id(), QString::number(item->id.bare));
	add(tr::lng_message_details_from(), FormatPeer(item->from()));
	add(tr::lng_message_details_sent(), FormatDate(item->date()));
	if (const auto edited = item->Get<HistoryMessageEdited>()) {
		if (edited->date) {
			add(tr::lng_message_details_edited(), FormatDate(edited->date));
		}
	}
	if (const auto forwarded = item->Get<HistoryMessageForwarded>()) {
		if (const auto sender = forwarded->originalSender) {
			add(tr::lng_message_details_forwarded_from(), FormatPeer(sender));
		} else if (const auto &hidden = forwarded->originalHiddenSenderInfo) {
			add(tr::lng_message_details_forwarded_from(), hidden->name);
		}
		if (forwarded->originalDate) {
			add(
				tr::lng_message_details_original(),
				FormatDate(forwarded->originalDate));
		}
	}
	if (const auto views = item->Get<HistoryMessageViews>()) {
		addCount(tr::lng_message_details_views(), views->views.count);
		addCount(tr::lng_message_details_forwards(), views->forwardsCount);
		addCount(tr::lng_message_details_replies(), views->replies.count);
	}
	addCount(
		tr::lng_message_details_characters(),
		int(item->originalText().text.size()));

	const auto media = item->media();
	if (const auto photo = media ? media->photo() : nullptr) {
		const auto bytes = photo->imageByteSize(Data::PhotoSize::Large);
		if (bytes > 0) {
			add(tr::lng_message_details_size(), Ui::FormatSizeText(bytes));
		}
		add(
			tr::lng_message_details_resolution(),
			FormatResolution({ photo->width(), photo->height() }));
	} else if (const auto document = media ? media->document() : nullptr) {
		add(tr::lng_message_details_file(), document->filename());
		add(tr::lng_message_details_type(), document->mimeString());
		if (document->size > 0) {
			add(
				tr::lng_message_details_size(),
				Ui::FormatSizeText(document->size));
		}
		const auto video = document->video();
		const auto resolution = (video && !video->realVideoSize.isEmpty())
			? video->realVideoSize
			: document->dimensions;
		if (!resolution.isEmpty()) {
			add(
				tr::lng_message_details_resolution(),
				FormatResolution(resolution));
		}
		if (const auto duration = document->duration(); duration > 0) {
			add(
				tr::lng_message_details_duration(),
				Ui::FormatDurationText(duration / 1000));
			if (document->size > 0) {
				add(
					tr::lng_message_details_bitrate(),
					FormatBitrate(document->size, duration));
			}
		}
		if (video) {
			add(tr::lng_message_details_codec(), video->codec);
		}
	}

	box->addButton(tr::lng_box_ok(), [=] { box->closeBox(); });
}
