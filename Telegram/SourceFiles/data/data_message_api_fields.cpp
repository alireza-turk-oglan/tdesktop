/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "data/data_message_api_fields.h"

#include "data/data_channel.h"
#include "data/data_document.h"
#include "data/data_forum_topic.h"
#include "data/data_media_types.h"
#include "data/data_peer.h"
#include "data/data_peer_values.h"
#include "data/data_photo.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "main/main_session.h"

namespace Data {
namespace {

class Fields final {
public:
	void add(const QString &name, const QString &value) {
		if (!value.isEmpty()) {
			_list.push_back({ name, value });
		}
	}
	void addNumber(const QString &name, int64 value) {
		if (value) {
			add(name, QString::number(value));
		}
	}
	void addUnknown(const QString &name) {
		_list.push_back({ name });
	}

	[[nodiscard]] std::vector<ApiField> take() {
		return std::move(_list);
	}

private:
	std::vector<ApiField> _list;

};

// Other chats have separate message ids for each of the accounts in them.
[[nodiscard]] bool SameMessageIdsForAll(not_null<HistoryItem*> item) {
	return item->history()->peer->isChannel();
}

[[nodiscard]] TimeId EditDate(not_null<HistoryItem*> item) {
	const auto edited = item->Get<HistoryMessageEdited>();
	return edited ? edited->date : TimeId();
}

[[nodiscard]] int64 GroupedId(not_null<HistoryItem*> item) {
	return int64(item->groupId().raw());
}

[[nodiscard]] int64 ReplyToId(not_null<HistoryItem*> item) {
	const auto reply = item->replyToFullId();
	return (reply.peer == item->history()->peer->id && IsServerMsgId(reply.msg))
		? reply.msg.bare
		: 0;
}

[[nodiscard]] int64 TopicId(not_null<HistoryItem*> item) {
	const auto topic = item->topic();
	return (topic && !topic->isGeneral()) ? topic->rootId().bare : 0;
}

[[nodiscard]] QString TelegramApiPeer(not_null<PeerData*> peer) {
	const auto bare = QString::number(
		peer->id.value & PeerId::kChatTypeMask);
	return (peer->isChannel()
		? u"channel_id: "_q
		: peer->isChat()
		? u"chat_id: "_q
		: u"user_id: "_q) + bare;
}

[[nodiscard]] QString BotApiChatType(not_null<PeerData*> peer) {
	return peer->isUser()
		? u"private"_q
		: peer->isChat()
		? u"group"_q
		: peer->isMegagroup()
		? u"supergroup"_q
		: u"channel"_q;
}

[[nodiscard]] QString BotApiDocumentType(not_null<DocumentData*> document) {
	return document->sticker()
		? u"sticker"_q
		: document->isVideoMessage()
		? u"video_note"_q
		: document->isVoiceMessage()
		? u"voice"_q
		: document->isAnimation()
		? u"animation"_q
		: document->isVideoFile()
		? u"video"_q
		: document->isSong()
		? u"audio"_q
		: u"document"_q;
}

void AddBotApiForward(
		Fields &fields,
		not_null<HistoryMessageForwarded*> forwarded) {
	if (forwarded->story) {
		return;
	}
	const auto type = u"forward_origin.type"_q;
	if (const auto sender = forwarded->originalSender) {
		const auto id = BotApiPeerId(sender);
		if (sender->isUser()) {
			fields.add(type, u"user"_q);
			fields.add(u"forward_origin.sender_user.id"_q, id);
		} else if (sender->isBroadcast()) {
			fields.add(type, u"channel"_q);
			fields.add(u"forward_origin.chat.id"_q, id);
			fields.addNumber(
				u"forward_origin.message_id"_q,
				forwarded->originalId.bare);
		} else {
			fields.add(type, u"chat"_q);
			fields.add(u"forward_origin.sender_chat.id"_q, id);
		}
	} else if (const auto &hidden = forwarded->originalHiddenSenderInfo) {
		fields.add(type, u"hidden_user"_q);
		fields.add(u"forward_origin.sender_user_name"_q, hidden->name);
	} else {
		return;
	}
	fields.addNumber(u"forward_origin.date"_q, forwarded->originalDate);
}

} // namespace

std::vector<ApiField> TelegramApiFields(not_null<HistoryItem*> item) {
	auto result = Fields();
	if (item->isRegular()) {
		result.addNumber(u"id"_q, item->id.bare);
	}
	result.add(u"peer_id"_q, TelegramApiPeer(item->history()->peer));
	if (!item->isPost()) {
		result.add(u"from_id"_q, TelegramApiPeer(item->from()));
	}
	result.addNumber(u"date"_q, item->date());
	result.addNumber(u"edit_date"_q, EditDate(item));
	result.addNumber(u"grouped_id"_q, GroupedId(item));
	const auto topicId = TopicId(item);
	const auto replyToId = ReplyToId(item);
	if (replyToId && topicId && replyToId != topicId) {
		result.addNumber(u"reply_to.reply_to_msg_id"_q, replyToId);
		result.addNumber(u"reply_to.reply_to_top_id"_q, topicId);
	} else {
		// A message sent right to a topic is a reply to its first message.
		result.addNumber(
			u"reply_to.reply_to_msg_id"_q,
			replyToId ? replyToId : topicId);
	}
	if (const auto bot = item->viaBot()) {
		result.addNumber(u"via_bot_id"_q, peerToUser(bot->id).bare);
	}
	if (const auto forwarded = item->Get<HistoryMessageForwarded>()) {
		if (const auto sender = forwarded->originalSender) {
			result.add(u"fwd_from.from_id"_q, TelegramApiPeer(sender));
		} else if (const auto &hidden = forwarded->originalHiddenSenderInfo) {
			result.add(u"fwd_from.from_name"_q, hidden->name);
		}
		result.addNumber(
			u"fwd_from.channel_post"_q,
			forwarded->originalId.bare);
		result.addNumber(u"fwd_from.date"_q, forwarded->originalDate);
	}
	const auto media = item->media();
	if (const auto photo = media ? media->photo() : nullptr) {
		result.addNumber(u"photo.id"_q, int64(photo->id));
	} else if (const auto document = media ? media->document() : nullptr) {
		result.addNumber(u"document.id"_q, int64(document->id));
		result.add(u"document.mime_type"_q, document->mimeString());
		result.addNumber(u"document.size"_q, document->size);
	}
	return result.take();
}

std::vector<ApiField> BotApiFields(not_null<HistoryItem*> item) {
	auto result = Fields();
	const auto peer = item->history()->peer;
	const auto user = peer->asUser();
	const auto sameIds = SameMessageIdsForAll(item);
	if (!sameIds) {
		result.addUnknown(u"message_id"_q);
	} else if (item->isRegular()) {
		result.addNumber(u"message_id"_q, item->id.bare);
	}
	result.addNumber(u"message_thread_id"_q, sameIds ? TopicId(item) : 0);

	// For a bot the chat with it is the chat with the current user.
	const auto chat = (user && user->isBot())
		? not_null<PeerData*>(peer->session().user())
		: peer;
	result.add(u"chat.id"_q, BotApiPeerId(chat));
	result.add(u"chat.type"_q, BotApiChatType(chat));
	result.add(u"chat.username"_q, chat->username());

	const auto from = item->from();
	result.add(
		from->isUser() ? u"from.id"_q : u"sender_chat.id"_q,
		BotApiPeerId(from));
	result.addNumber(u"date"_q, item->date());
	result.addNumber(u"edit_date"_q, EditDate(item));
	result.addNumber(u"media_group_id"_q, GroupedId(item));
	result.addNumber(
		u"reply_to_message.message_id"_q,
		sameIds ? ReplyToId(item) : 0);
	if (const auto bot = item->viaBot()) {
		result.add(u"via_bot.id"_q, BotApiPeerId(bot));
	}
	if (const auto forwarded = item->Get<HistoryMessageForwarded>()) {
		AddBotApiForward(result, forwarded);
	}
	const auto media = item->media();
	if (const auto document = media ? media->document() : nullptr) {
		const auto type = BotApiDocumentType(document);
		result.add(type + u".mime_type"_q, document->mimeString());
		result.addNumber(type + u".file_size"_q, document->size);
	}
	return result.take();
}

} // namespace Data
