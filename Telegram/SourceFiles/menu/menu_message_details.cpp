/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_message_details.h"

#include "boxes/message_json_box.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_forum_topic.h"
#include "data/data_media_types.h"
#include "data/data_message_api_fields.h"
#include "data/data_peer.h"
#include "data/data_peer_values.h"
#include "data/data_photo.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "lang/lang_keys.h"
#include "lang/lang_tag.h"
#include "main/main_session.h"
#include "menu/menu_chat_details.h"
#include "menu/menu_details_list.h"
#include "menu/menu_submenu_placement.h"
#include "ui/text/format_values.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_chat.h"
#include "styles/style_menu_icons.h"

namespace Menu {
namespace {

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

[[nodiscard]] Details CollectMessage(not_null<HistoryItem*> item) {
	auto result = Details();
	const auto from = item->from();
	result.add(
		tr::lng_message_details_id,
		QString::number(item->id.bare));
	result.addPeer(
		tr::lng_message_details_from,
		tr::lng_message_details_from_id,
		from);
	result.add(
		tr::lng_message_details_from_username,
		FormatDetailsUsername(from));
	result.add(tr::lng_message_details_sent, FormatDetailsDate(item->date()));
	if (const auto edited = item->Get<HistoryMessageEdited>()) {
		if (edited->date) {
			result.add(
				tr::lng_message_details_edited,
				FormatDetailsDate(edited->date));
		}
	}
	if (const auto forwarded = item->Get<HistoryMessageForwarded>()) {
		if (const auto sender = forwarded->originalSender) {
			result.addPeer(
				tr::lng_message_details_forwarded_from,
				tr::lng_message_details_forwarded_id,
				sender);
		} else if (const auto &hidden = forwarded->originalHiddenSenderInfo) {
			result.add(
				tr::lng_message_details_forwarded_from,
				hidden->name);
		}
		if (forwarded->originalDate) {
			result.add(
				tr::lng_message_details_original,
				FormatDetailsDate(forwarded->originalDate));
		}
	}
	if (const auto bot = item->viaBot()) {
		result.add(tr::lng_message_details_via, FormatDetailsUsername(bot));
	}
	if (const auto post = item->Get<HistoryMessageSigned>()) {
		if (!post->isAnonymousRank) {
			result.add(tr::lng_message_details_author, post->author);
		}
	}
	result.addCount(tr::lng_message_details_boosts, item->boostsApplied());
	result.addCount(tr::lng_message_details_stars, item->starsPaid());
	if (const auto views = item->Get<HistoryMessageViews>()) {
		result.addCount(tr::lng_message_details_views, views->views.count);
		result.addCount(
			tr::lng_message_details_forwards,
			views->forwardsCount);
		result.addCount(
			tr::lng_message_details_replies,
			views->replies.count);
	}
	result.addCount(
		tr::lng_message_details_characters,
		int(item->originalText().text.size()));
	return result;
}

[[nodiscard]] Details CollectFile(not_null<HistoryItem*> item) {
	auto result = Details();
	const auto media = item->media();
	if (const auto photo = media ? media->photo() : nullptr) {
		const auto bytes = photo->imageByteSize(Data::PhotoSize::Large);
		if (bytes > 0) {
			result.add(
				tr::lng_message_details_size,
				Ui::FormatSizeText(bytes));
		}
		result.add(
			tr::lng_message_details_resolution,
			FormatResolution({ photo->width(), photo->height() }));
	} else if (const auto document = media ? media->document() : nullptr) {
		result.add(tr::lng_message_details_file, document->filename());
		result.add(tr::lng_message_details_type, document->mimeString());
		if (document->size > 0) {
			result.add(
				tr::lng_message_details_size,
				Ui::FormatSizeText(document->size));
		}
		const auto video = document->video();
		const auto resolution = (video && !video->realVideoSize.isEmpty())
			? video->realVideoSize
			: document->dimensions;
		if (!resolution.isEmpty()) {
			result.add(
				tr::lng_message_details_resolution,
				FormatResolution(resolution));
		}
		if (const auto duration = document->duration(); duration > 0) {
			result.add(
				tr::lng_message_details_duration,
				Ui::FormatDurationText(duration / 1000));
			if (document->size > 0) {
				result.add(
					tr::lng_message_details_bitrate,
					FormatBitrate(document->size, duration));
			}
		}
		if (video) {
			result.add(tr::lng_message_details_codec, video->codec);
		}
	}
	return result;
}

[[nodiscard]] Details CollectChat(not_null<HistoryItem*> item) {
	auto result = CollectChatDetails(item->history()->peer);
	if (const auto topic = item->topic()) {
		result.add(tr::lng_message_details_topic, topic->title());
		result.add(
			tr::lng_message_details_topic_id,
			QString::number(topic->rootId().bare));
	}
	const auto channel = item->history()->peer->asChannel();
	if (channel && channel->slowmodeSeconds() > 0) {
		result.add(
			tr::lng_message_details_slowmode,
			Ui::FormatDurationWords(channel->slowmodeSeconds()));
	}
	return result;
}

} // namespace

void AddMessageDetailsAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<HistoryItem*> item,
		not_null<Window::SessionController*> controller) {
	const auto details = menu->ensureSubmenu(
		menu->addAction(
			tr::lng_context_message_details(tr::now),
			Fn<void()>(),
			&st::menuIconInfo),
		st::popupMenuWithIcons);
	const auto addSection = [&](
			const tr::phrase<> &title,
			const style::icon &icon) {
		return details->ensureSubmenu(
			details->addAction(title(tr::now), Fn<void()>(), &icon),
			st::messageDetailsMenu);
	};

	FillDetailsSubmenu(
		addSection(tr::lng_message_details_message, st::menuIconChatBubble),
		CollectMessage(item),
		controller);
	if (const auto file = CollectFile(item); !file.list().empty()) {
		FillDetailsSubmenu(
			addSection(tr::lng_message_details_media, st::menuIconFile),
			file,
			controller);
	}

	const auto itemId = item->fullId();
	const auto addApi = [&](
			const tr::phrase<> &title,
			std::vector<Data::ApiField> &&fields) {
		auto list = Details();
		list.add(std::move(fields));
		FillDetailsSubmenu(
			addSection(title, st::menuIconInfo),
			list,
			controller);
	};
	const auto addTechnical = [&] {
		details->addSeparator();
		addApi(
			tr::lng_message_details_telegram_api,
			Data::TelegramApiFields(item));
		addApi(tr::lng_message_details_bot_api, Data::BotApiFields(item));
		if (CanShowMessageJson(item)) {
			const auto json = details->ensureSubmenu(
				details->addAction(
					tr::lng_member_info_json(tr::now),
					Fn<void()>(),
					&st::menuIconFile),
				st::popupMenuWithIcons);
			const auto addJson = [&](
					const tr::phrase<> &title,
					MessageJsonType type) {
				json->addAction(title(tr::now), [=] {
					controller->show(Box(
						MessageJsonBox,
						controller,
						itemId,
						type));
				}, &st::menuIconFile);
			};
			addJson(
				tr::lng_message_details_telegram_api,
				MessageJsonType::TelegramApi);
			addJson(
				tr::lng_message_details_bot_api,
				MessageJsonType::BotApi);
		}
	};

	const auto peer = item->history()->peer;
	if (!peer->isChat() && !peer->isChannel()) {
		addTechnical();
		KeepSubmenusAside(menu);
		return;
	}
	const auto section = peer->isBroadcast()
		? addSection(tr::lng_message_details_channel, st::menuIconChannel)
		: addSection(tr::lng_message_details_group, st::menuIconGroups);
	const auto owner = &item->history()->owner();
	FillDetailsSubmenu(section, peer, [=] {
		const auto item = owner->message(itemId);
		return item ? CollectChat(item) : Details();
	}, controller);

	addTechnical();
	peer->updateFull();
	KeepSubmenusAside(menu);
}

} // namespace Menu
