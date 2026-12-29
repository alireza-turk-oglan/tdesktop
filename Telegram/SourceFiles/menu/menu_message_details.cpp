/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_message_details.h"

#include "base/unixtime.h"
#include "boxes/message_json_box.h"
#include "data/data_changes.h"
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
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "lang/lang_jalali.h"
#include "lang/lang_keys.h"
#include "lang/lang_tag.h"
#include "main/main_session.h"
#include "ui/text/format_values.h"
#include "ui/text/text_entity.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_chat.h"
#include "styles/style_menu_icons.h"

namespace Menu {
namespace {

struct Detail {
	QString label;
	QString value;
	QString readable; // Shown instead of the value, if any.
};

[[nodiscard]] QString FormatDate(TimeId date) {
	const auto parsed = base::unixtime::parse(date);
	return langDateShort(parsed.date())
		+ ' '
		+ parsed.time().toString(u"HH:mm:ss"_q);
}

[[nodiscard]] QString FormatApiField(const Data::ApiField &field) {
	switch (field.type) {
	case Data::ApiFieldType::Date:
		return FormatDate(field.value.toInt());
	case Data::ApiFieldType::Size:
		return Ui::FormatSizeText(field.value.toLongLong());
	}
	return QString();
}

class Details final {
public:
	void add(const tr::phrase<> &label, const QString &value) {
		if (!value.isEmpty()) {
			_list.push_back({ label(tr::now), value });
		}
	}
	void add(std::vector<Data::ApiField> &&fields) {
		for (const auto &field : fields) {
			_list.push_back({
				field.name,
				field.value,
				FormatApiField(field),
			});
		}
	}
	void addCount(const tr::phrase<> &label, int count) {
		if (count > 0) {
			add(label, Lang::FormatCountDecimal(count));
		}
	}
	void addPeer(
			const tr::phrase<> &label,
			const tr::phrase<> &idLabel,
			not_null<PeerData*> peer) {
		add(label, peer->name());
		add(idLabel, Data::BotApiPeerId(peer));
	}

	[[nodiscard]] const std::vector<Detail> &list() const {
		return _list;
	}

private:
	std::vector<Detail> _list;

};

[[nodiscard]] QString FormatUsername(not_null<PeerData*> peer) {
	const auto username = peer->username();
	return username.isEmpty() ? QString() : ('@' + username);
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
		FormatUsername(from));
	result.add(tr::lng_message_details_sent, FormatDate(item->date()));
	if (const auto edited = item->Get<HistoryMessageEdited>()) {
		if (edited->date) {
			result.add(
				tr::lng_message_details_edited,
				FormatDate(edited->date));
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
				FormatDate(forwarded->originalDate));
		}
	}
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

// What the server hasn't sent yet or doesn't show to the user is left out.
[[nodiscard]] Details CollectChat(not_null<HistoryItem*> item) {
	auto result = Details();
	const auto peer = item->history()->peer;
	result.addPeer(
		tr::lng_message_details_chat_name,
		tr::lng_message_details_chat_id,
		peer);
	const auto username = peer->username();
	result.add(
		tr::lng_message_details_from_username,
		FormatUsername(peer));
	if (!username.isEmpty()) {
		result.add(
			tr::lng_message_details_chat_link,
			peer->session().createInternalLinkFull(username));
	}
	result.add(tr::lng_message_details_chat_type, FormatChatType(peer));
	if (const auto topic = item->topic()) {
		result.add(tr::lng_message_details_topic, topic->title());
		result.add(
			tr::lng_message_details_topic_id,
			QString::number(topic->rootId().bare));
	}
	if (const auto chat = peer->asChat()) {
		result.addCount(tr::lng_message_details_members, chat->count);
		if (chat->date > 0) {
			result.add(
				tr::lng_message_details_created,
				FormatDate(chat->date));
		}
	} else if (const auto channel = peer->asChannel()) {
		if (channel->membersCountKnown()) {
			result.addCount(
				tr::lng_message_details_members,
				channel->membersCount());
		}
		if (channel->wasFullUpdated() && channel->hasAdminRights()) {
			result.addCount(
				tr::lng_message_details_admins,
				channel->adminsCount());
		}
		if (const auto linked = channel->discussionLink()) {
			result.add(tr::lng_message_details_linked, linked->name());
		}
		if (channel->slowmodeSeconds() > 0) {
			result.add(
				tr::lng_message_details_slowmode,
				Ui::FormatDurationWords(channel->slowmodeSeconds()));
		}
		// For a member the server sends the date of joining here.
		if (channel->date > 0) {
			result.add(
				((channel->amIn() && !channel->amCreator())
					? tr::lng_message_details_joined
					: tr::lng_message_details_created),
				FormatDate(channel->date));
		}
	}
	result.add(tr::lng_message_details_about, peer->about());
	return result;
}

void FillSubmenu(
		not_null<Ui::PopupMenu*> menu,
		const Details &details,
		not_null<Window::SessionController*> controller) {
	const auto copy = [=](const QString &text) {
		return [=] {
			TextUtilities::SetClipboardText(TextForMimeData::Simple(text));
			controller->showToast(tr::lng_text_copied(tr::now));
		};
	};
	const auto &font = menu->st().menu.itemStyle.font;
	auto all = QStringList();
	for (const auto &[label, value, readable] : details.list()) {
		if (value.isEmpty()) {
			menu->addAction(
				label + '\t' + tr::lng_message_details_bot_only(tr::now),
				Fn<void()>(),
				&st::menuIconCopy)->setEnabled(false);
			continue;
		}
		menu->addAction(
			label + '\t' + font->elided(
				readable.isEmpty() ? value.simplified() : readable,
				st::messageDetailsValueWidth,
				Qt::ElideMiddle),
			copy(value),
			&st::menuIconCopy);
		all.push_back(label
			+ u": "_q
			+ value
			+ (readable.isEmpty() ? QString() : (u" ("_q + readable + ')')));
	}
	menu->addSeparator();
	menu->addAction(
		tr::lng_message_details_copy_all(tr::now),
		copy(all.join('\n')),
		&st::menuIconCopy);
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

	FillSubmenu(
		addSection(tr::lng_message_details_message, st::menuIconChatBubble),
		CollectMessage(item),
		controller);
	if (const auto file = CollectFile(item); !file.list().empty()) {
		FillSubmenu(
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
		FillSubmenu(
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
			const auto addJson = [&](
					const tr::phrase<> &title,
					MessageJsonType type) {
				details->addAction(title(tr::now), [=] {
					controller->show(Box(
						MessageJsonBox,
						controller,
						itemId,
						type));
				}, &st::menuIconFile);
			};
			addJson(
				tr::lng_message_details_json,
				MessageJsonType::TelegramApi);
			addJson(
				tr::lng_message_details_bot_json,
				MessageJsonType::BotApi);
		}
	};

	const auto peer = item->history()->peer;
	if (!peer->isChat() && !peer->isChannel()) {
		addTechnical();
		return;
	}
	const auto section = peer->isBroadcast()
		? addSection(tr::lng_message_details_channel, st::menuIconChannel)
		: addSection(tr::lng_message_details_group, st::menuIconGroups);
	FillSubmenu(section, CollectChat(item), controller);

	addTechnical();

	const auto owner = &item->history()->owner();
	peer->session().changes().peerUpdates(
		peer,
		Data::PeerUpdate::Flag::FullInfo
	) | rpl::on_next([=] {
		// Not under the mouse of the user.
		const auto item = owner->message(itemId);
		if (item && section->isHidden()) {
			section->clearActions();
			FillSubmenu(section, CollectChat(item), controller);
		}
	}, section->lifetime());
	peer->updateFull();
}

} // namespace Menu
