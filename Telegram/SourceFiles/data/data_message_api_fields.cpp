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
#include "data/data_poll.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "data/stickers/data_custom_emoji.h"
#include "data/stickers/data_stickers.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "main/main_session.h"
#include "ui/text/text_entity.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>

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
	void addDate(const QString &name, TimeId value) {
		if (value) {
			_list.push_back({
				name,
				QString::number(value),
				ApiFieldType::Date,
			});
		}
	}
	void addSize(const QString &name, int64 value) {
		if (value) {
			_list.push_back({
				name,
				QString::number(value),
				ApiFieldType::Size,
			});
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

// For a bot the chat with it is the chat with the current user.
[[nodiscard]] not_null<PeerData*> BotApiChat(not_null<HistoryItem*> item) {
	const auto peer = item->history()->peer;
	const auto user = peer->asUser();
	return (user && user->isBot())
		? not_null<PeerData*>(peer->session().user())
		: peer;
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
	fields.addDate(u"forward_origin.date"_q, forwarded->originalDate);
}

class JsonObject final {
public:
	void addRaw(const QString &name, const QString &json) {
		if (!json.isEmpty()) {
			_lines.push_back('"' + name + u"\": "_q + json);
		}
	}
	void add(const QString &name, const QString &value) {
		if (!value.isEmpty()) {
			addRaw(name, JsonString(value));
		}
	}
	void addNumber(const QString &name, int64 value) {
		if (value) {
			addRaw(name, QString::number(value));
		}
	}
	void addBool(const QString &name, bool value) {
		addRaw(name, value ? u"true"_q : u"false"_q);
	}
	void addTrue(const QString &name, bool value) {
		if (value) {
			addBool(name, true);
		}
	}

	[[nodiscard]] QString json() const {
		return JsonBlock('{', _lines, '}');
	}

	[[nodiscard]] static QString JsonString(const QString &value) {
		const auto array = QJsonDocument(QJsonArray{ value }).toJson(
			QJsonDocument::Compact);
		return QString::fromUtf8(array.mid(1, array.size() - 2));
	}
	[[nodiscard]] static QString JsonBlock(
			QChar open,
			const QStringList &lines,
			QChar close) {
		if (lines.isEmpty()) {
			return QString(open) + close;
		}
		auto inner = '\n' + lines.join(u",\n"_q);
		inner.replace('\n', u"\n  "_q);
		return open + inner + '\n' + close;
	}

private:
	QStringList _lines;

};

[[nodiscard]] QString JsonArray(const QStringList &values) {
	return values.isEmpty()
		? QString()
		: JsonObject::JsonBlock('[', values, ']');
}

[[nodiscard]] QString UserJson(not_null<UserData*> user) {
	auto result = JsonObject();
	result.addRaw(u"id"_q, BotApiPeerId(user));
	result.addBool(u"is_bot"_q, user->isBot());
	result.add(u"first_name"_q, user->firstName);
	result.add(u"last_name"_q, user->lastName);
	result.add(u"username"_q, user->username());
	result.addTrue(u"is_premium"_q, user->isPremium());
	return result.json();
}

[[nodiscard]] QString ChatJson(not_null<PeerData*> peer) {
	auto result = JsonObject();
	result.addRaw(u"id"_q, BotApiPeerId(peer));
	if (const auto user = peer->asUser()) {
		result.add(u"first_name"_q, user->firstName);
		result.add(u"last_name"_q, user->lastName);
	} else {
		result.add(u"title"_q, peer->name());
	}
	result.add(u"username"_q, peer->username());
	result.add(u"type"_q, BotApiChatType(peer));
	result.addTrue(u"is_forum"_q, peer->isForum());
	return result.json();
}

[[nodiscard]] QString ForwardOriginJson(
		not_null<const HistoryMessageForwarded*> forwarded) {
	if (forwarded->story) {
		return QString();
	}
	auto result = JsonObject();
	const auto type = u"type"_q;
	if (const auto sender = forwarded->originalSender) {
		if (const auto user = sender->asUser()) {
			result.add(type, u"user"_q);
			result.addRaw(u"sender_user"_q, UserJson(user));
		} else if (sender->isBroadcast()) {
			result.add(type, u"channel"_q);
			result.addRaw(u"chat"_q, ChatJson(sender));
			result.addNumber(u"message_id"_q, forwarded->originalId.bare);
		} else {
			result.add(type, u"chat"_q);
			result.addRaw(u"sender_chat"_q, ChatJson(sender));
		}
		result.add(u"author_signature"_q, forwarded->originalPostAuthor);
	} else if (const auto &hidden = forwarded->originalHiddenSenderInfo) {
		result.add(type, u"hidden_user"_q);
		result.add(u"sender_user_name"_q, hidden->name);
	} else {
		return QString();
	}
	result.addNumber(u"date"_q, forwarded->originalDate);
	return result.json();
}

[[nodiscard]] QString BotApiEntityType(const EntityInText &entity) {
	switch (entity.type()) {
	case EntityType::Mention: return u"mention"_q;
	case EntityType::Hashtag: return u"hashtag"_q;
	case EntityType::Cashtag: return u"cashtag"_q;
	case EntityType::BotCommand: return u"bot_command"_q;
	case EntityType::Url: return u"url"_q;
	case EntityType::Email: return u"email"_q;
	case EntityType::Phone: return u"phone_number"_q;
	case EntityType::BankCard: return u"bank_card_number"_q;
	case EntityType::TonAddress: return u"ton_address"_q;
	case EntityType::Bold: return u"bold"_q;
	case EntityType::Italic: return u"italic"_q;
	case EntityType::Underline: return u"underline"_q;
	case EntityType::StrikeOut: return u"strikethrough"_q;
	case EntityType::Spoiler: return u"spoiler"_q;
	case EntityType::Blockquote: return entity.data().isEmpty()
		? u"blockquote"_q
		: u"expandable_blockquote"_q;
	case EntityType::Code: return u"code"_q;
	case EntityType::Pre: return u"pre"_q;
	case EntityType::CustomUrl: return u"text_link"_q;
	case EntityType::MentionName: return u"text_mention"_q;
	case EntityType::CustomEmoji: return u"custom_emoji"_q;
	case EntityType::FormattedDate: return u"date_time"_q;
	default: return QString();
	}
}

[[nodiscard]] QString EntitiesJson(
		not_null<Session*> owner,
		const EntitiesInText &entities) {
	auto result = QStringList();
	for (const auto &entity : entities) {
		const auto type = BotApiEntityType(entity);
		if (type.isEmpty()) {
			continue;
		}
		auto object = JsonObject();
		object.addRaw(u"offset"_q, QString::number(entity.offset()));
		object.addRaw(u"length"_q, QString::number(entity.length()));
		object.add(u"type"_q, type);
		switch (entity.type()) {
		case EntityType::Pre:
			object.add(u"language"_q, entity.data());
			break;
		case EntityType::CustomUrl:
			object.add(u"url"_q, entity.data());
			break;
		case EntityType::CustomEmoji:
			object.add(
				u"custom_emoji_id"_q,
				QString::number(ParseCustomEmojiData(entity.data())));
			break;
		case EntityType::MentionName: {
			const auto fields = TextUtilities::MentionNameDataToFields(
				entity.data());
			if (const auto user = owner->userLoaded(UserId(fields.userId))) {
				object.addRaw(u"user"_q, UserJson(user));
			}
		} break;
		case EntityType::FormattedDate:
			object.addNumber(
				u"unix_time"_q,
				DeserializeFormattedDateData(entity.data()).first);
			break;
		default: break;
		}
		result.push_back(object.json());
	}
	return JsonArray(result);
}

[[nodiscard]] QString PhotoSizeJson(int width, int height, int64 bytes) {
	auto result = JsonObject();
	result.addNumber(u"file_size"_q, bytes);
	result.addNumber(u"width"_q, width);
	result.addNumber(u"height"_q, height);
	return result.json();
}

[[nodiscard]] QString PhotoJson(const MTPPhoto &photo) {
	auto result = QStringList();
	photo.match([&](const MTPDphoto &data) {
		for (const auto &size : data.vsizes().v) {
			size.match([&](const MTPDphotoSize &data) {
				result.push_back(PhotoSizeJson(
					data.vw().v,
					data.vh().v,
					data.vsize().v));
			}, [&](const MTPDphotoCachedSize &data) {
				result.push_back(PhotoSizeJson(
					data.vw().v,
					data.vh().v,
					data.vbytes().v.size()));
			}, [&](const MTPDphotoSizeProgressive &data) {
				const auto &sizes = data.vsizes().v;
				result.push_back(PhotoSizeJson(
					data.vw().v,
					data.vh().v,
					sizes.isEmpty() ? 0 : sizes.back().v));
			}, [](const auto &) {
			});
		}
	}, [](const MTPDphotoEmpty &) {
	});
	return JsonArray(result);
}

[[nodiscard]] QString DocumentJson(
		not_null<DocumentData*> document,
		const QString &type) {
	auto result = JsonObject();
	const auto duration = document->duration() / 1000;
	const auto size = document->dimensions;
	if (type == u"video_note"_q) {
		result.addNumber(u"length"_q, size.width());
	} else if (type != u"document"_q) {
		result.addNumber(u"width"_q, size.width());
		result.addNumber(u"height"_q, size.height());
	}
	if (const auto sticker = document->sticker()) {
		result.add(u"emoji"_q, sticker->alt);
		result.addBool(u"is_animated"_q, sticker->isLottie());
		result.addBool(u"is_video"_q, sticker->isWebm());
		result.add(u"type"_q, (sticker->setType == StickersType::Emoji)
			? u"custom_emoji"_q
			: (sticker->setType == StickersType::Masks)
			? u"mask"_q
			: u"regular"_q);
	} else {
		if (type != u"document"_q) {
			result.addRaw(u"duration"_q, QString::number(duration));
		}
		if (const auto song = document->song()) {
			result.add(u"performer"_q, song->performer);
			result.add(u"title"_q, song->title);
		}
		if (type != u"video_note"_q) {
			if (type != u"voice"_q) {
				result.add(u"file_name"_q, document->filename());
			}
			result.add(u"mime_type"_q, document->mimeString());
		}
	}
	result.addNumber(u"file_size"_q, document->size);
	return result.json();
}

[[nodiscard]] QString PollJson(not_null<PollData*> poll) {
	auto options = QStringList();
	for (const auto &answer : poll->answers) {
		auto option = JsonObject();
		option.add(u"text"_q, answer.text.text);
		option.addRaw(u"voter_count"_q, QString::number(answer.votes));
		options.push_back(option.json());
	}
	auto result = JsonObject();
	result.add(u"id"_q, QString::number(poll->id));
	result.add(u"question"_q, poll->question.text);
	result.addRaw(u"options"_q, JsonArray(options));
	result.addRaw(
		u"total_voter_count"_q,
		QString::number(poll->totalVoters));
	result.addBool(u"is_closed"_q, poll->closed());
	result.addBool(u"is_anonymous"_q, !poll->publicVotes());
	result.add(u"type"_q, poll->quiz() ? u"quiz"_q : u"regular"_q);
	result.addBool(u"allows_multiple_answers"_q, poll->multiChoice());
	return result.json();
}

[[nodiscard]] QString LocationJson(
		const MTPGeoPoint &point,
		int livePeriod = 0) {
	return point.match([&](const MTPDgeoPoint &data) {
		auto result = JsonObject();
		result.addRaw(
			u"latitude"_q,
			QString::number(data.vlat().v, 'f', 6));
		result.addRaw(
			u"longitude"_q,
			QString::number(data.vlong().v, 'f', 6));
		result.addNumber(u"live_period"_q, livePeriod);
		return result.json();
	}, [](const MTPDgeoPointEmpty &) {
		return QString();
	});
}

// Photos have more sizes there than the app keeps, places are only there.
void AddServerMediaJson(JsonObject &to, const MTPMessageMedia &media) {
	media.match([&](const MTPDmessageMediaPhoto &data) {
		if (const auto photo = data.vphoto()) {
			to.addRaw(u"photo"_q, PhotoJson(*photo));
		}
	}, [&](const MTPDmessageMediaGeo &data) {
		to.addRaw(u"location"_q, LocationJson(data.vgeo()));
	}, [&](const MTPDmessageMediaGeoLive &data) {
		to.addRaw(
			u"location"_q,
			LocationJson(data.vgeo(), data.vperiod().v));
	}, [&](const MTPDmessageMediaVenue &data) {
		const auto location = LocationJson(data.vgeo());
		auto venue = JsonObject();
		venue.addRaw(u"location"_q, location);
		venue.add(u"title"_q, qs(data.vtitle()));
		venue.add(u"address"_q, qs(data.vaddress()));
		if (qs(data.vprovider()) == u"foursquare"_q) {
			venue.add(u"foursquare_id"_q, qs(data.vvenue_id()));
			venue.add(u"foursquare_type"_q, qs(data.vvenue_type()));
		}
		to.addRaw(u"venue"_q, venue.json());
		to.addRaw(u"location"_q, location);
	}, [](const auto &) {
	});
}

void AddMediaJson(JsonObject &to, not_null<Media*> media) {
	if (const auto document = media->document()) {
		const auto type = BotApiDocumentType(document);
		to.addRaw(type, DocumentJson(document, type));
		if (type == u"animation"_q) {
			to.addRaw(
				u"document"_q,
				DocumentJson(document, u"document"_q));
		}
	} else if (const auto contact = media->sharedContact()) {
		auto object = JsonObject();
		object.add(u"phone_number"_q, contact->phoneNumber);
		object.add(u"first_name"_q, contact->firstName);
		object.add(u"last_name"_q, contact->lastName);
		object.addNumber(u"user_id"_q, contact->userId.bare);
		to.addRaw(u"contact"_q, object.json());
	} else if (const auto poll = media->poll()) {
		to.addRaw(u"poll"_q, PollJson(poll));
	} else if (const auto dice = dynamic_cast<MediaDice*>(media.get())) {
		auto object = JsonObject();
		object.add(u"emoji"_q, dice->emoji());
		object.addNumber(u"value"_q, dice->value());
		to.addRaw(u"dice"_q, object.json());
	}
}

[[nodiscard]] QString ButtonJson(const HistoryMessageMarkupButton &button) {
	using Type = HistoryMessageMarkupButton::Type;
	const auto data = QString::fromUtf8(button.data);
	const auto nested = [](const QString &name, const QString &value) {
		auto result = JsonObject();
		result.add(name, value);
		return result.json();
	};
	auto result = JsonObject();
	result.add(u"text"_q, button.text);
	switch (button.type) {
	case Type::Url:
	case Type::Auth: result.add(u"url"_q, data); break;
	case Type::Callback:
	case Type::CallbackWithPassword:
		result.add(u"callback_data"_q, data);
		break;
	case Type::WebView:
	case Type::SimpleWebView:
		result.addRaw(u"web_app"_q, nested(u"url"_q, data));
		break;
	case Type::SwitchInline:
		result.addRaw(
			u"switch_inline_query"_q,
			JsonObject::JsonString(data));
		break;
	case Type::SwitchInlineSame:
		result.addRaw(
			u"switch_inline_query_current_chat"_q,
			JsonObject::JsonString(data));
		break;
	case Type::CopyText:
		result.addRaw(u"copy_text"_q, nested(u"text"_q, data));
		break;
	case Type::Game:
		result.addRaw(u"callback_game"_q, u"{}"_q);
		break;
	case Type::Buy: result.addBool(u"pay"_q, true); break;
	default: break;
	}
	return result.json();
}

[[nodiscard]] QString ReplyMarkupJson(not_null<HistoryItem*> item) {
	const auto markup = item->inlineReplyMarkup();
	if (!markup) {
		return QString();
	}
	auto rows = QStringList();
	for (const auto &row : markup->data.rows) {
		auto buttons = QStringList();
		for (const auto &button : row) {
			buttons.push_back(ButtonJson(button));
		}
		if (!buttons.isEmpty()) {
			rows.push_back(JsonArray(buttons));
		}
	}
	if (rows.isEmpty()) {
		return QString();
	}
	auto result = JsonObject();
	result.addRaw(u"inline_keyboard"_q, JsonArray(rows));
	return result.json();
}

[[nodiscard]] QString MessageJson(
		not_null<HistoryItem*> item,
		const MTPMessage *message) {
	auto result = JsonObject();
	const auto sameIds = SameMessageIdsForAll(item);
	const auto topicId = sameIds ? TopicId(item) : 0;
	if (sameIds) {
		result.addNumber(u"message_id"_q, item->id.bare);
	}
	result.addNumber(u"message_thread_id"_q, topicId);
	const auto from = item->from();
	if (const auto user = from->asUser()) {
		result.addRaw(u"from"_q, UserJson(user));
	} else {
		result.addRaw(u"sender_chat"_q, ChatJson(from));
	}
	result.addNumber(u"date"_q, item->date());
	result.addRaw(u"chat"_q, ChatJson(BotApiChat(item)));
	if (const auto forwarded = item->Get<HistoryMessageForwarded>()) {
		result.addRaw(u"forward_origin"_q, ForwardOriginJson(forwarded));
	}
	result.addTrue(u"is_topic_message"_q, topicId != 0);
	result.addTrue(u"is_automatic_forward"_q, item->isDiscussionPost());
	if (message) {
		const auto reply = item->Get<HistoryMessageReply>();
		const auto to = reply ? reply->resolvedMessage.get() : nullptr;
		if (to && to->history() == item->history()) {
			result.addRaw(u"reply_to_message"_q, MessageJson(to, nullptr));
		}
	}
	if (const auto bot = item->viaBot()) {
		result.addRaw(u"via_bot"_q, UserJson(bot));
	}
	result.addNumber(u"edit_date"_q, EditDate(item));
	if (const auto groupedId = GroupedId(item)) {
		result.add(u"media_group_id"_q, QString::number(groupedId));
	}
	if (const auto msgsigned = item->Get<HistoryMessageSigned>()) {
		if (!msgsigned->isAnonymousRank) {
			result.add(u"author_signature"_q, msgsigned->author);
		}
	}
	if (const auto effectId = item->effectId()) {
		result.add(u"effect_id"_q, QString::number(effectId));
	}

	const auto media = item->media();
	const auto file = media && !media->webpage();
	if (file) {
		AddMediaJson(result, media);
		if (message) {
			message->match([&](const MTPDmessage &data) {
				if (const auto media = data.vmedia()) {
					AddServerMediaJson(result, *media);
				}
			}, [](const auto &) {
			});
		}
	}
	const auto &text = item->originalText();
	const auto entities = EntitiesJson(
		&item->history()->owner(),
		text.entities);
	result.add(file ? u"caption"_q : u"text"_q, text.text);
	result.addRaw(file ? u"caption_entities"_q : u"entities"_q, entities);
	if (file) {
		result.addTrue(
			u"show_caption_above_media"_q,
			item->invertMedia() && !text.empty());
		result.addTrue(u"has_media_spoiler"_q, media->hasSpoiler());
	}
	result.addRaw(u"reply_markup"_q, ReplyMarkupJson(item));
	return result.json();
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
	result.addDate(u"date"_q, item->date());
	result.addDate(u"edit_date"_q, EditDate(item));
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
		result.addDate(u"fwd_from.date"_q, forwarded->originalDate);
	}
	const auto media = item->media();
	if (const auto photo = media ? media->photo() : nullptr) {
		result.addNumber(u"photo.id"_q, int64(photo->id));
	} else if (const auto document = media ? media->document() : nullptr) {
		result.addNumber(u"document.id"_q, int64(document->id));
		result.add(u"document.mime_type"_q, document->mimeString());
		result.addSize(u"document.size"_q, document->size);
	}
	return result.take();
}

std::vector<ApiField> BotApiFields(not_null<HistoryItem*> item) {
	auto result = Fields();
	const auto sameIds = SameMessageIdsForAll(item);
	if (!sameIds) {
		result.addUnknown(u"message_id"_q);
	} else if (item->isRegular()) {
		result.addNumber(u"message_id"_q, item->id.bare);
	}
	result.addNumber(u"message_thread_id"_q, sameIds ? TopicId(item) : 0);

	const auto chat = BotApiChat(item);
	result.add(u"chat.id"_q, BotApiPeerId(chat));
	result.add(u"chat.type"_q, BotApiChatType(chat));
	result.add(u"chat.username"_q, chat->username());

	const auto from = item->from();
	result.add(
		from->isUser() ? u"from.id"_q : u"sender_chat.id"_q,
		BotApiPeerId(from));
	result.addDate(u"date"_q, item->date());
	result.addDate(u"edit_date"_q, EditDate(item));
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
		result.addSize(type + u".file_size"_q, document->size);
	}
	return result.take();
}

QString BotApiJson(not_null<HistoryItem*> item, const MTPMessage &message) {
	return MessageJson(item, &message);
}

} // namespace Data
