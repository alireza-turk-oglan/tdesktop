/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "api/api_peer_search.h"

#include "api/api_single_message_search.h"
#include "apiwrap.h"
#include "countries/countries_instance.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "dialogs/ui/chat_search_in.h" // IsHashOrCashtagSearchQuery
#include "history/history.h"
#include "main/main_session.h"

namespace Api {
namespace {

constexpr auto kMinSponsoredQueryLength = 4;
constexpr auto kTypedLimit = 50;
constexpr auto kMinPhoneLength = 10;
constexpr auto kMaxPhoneLength = 15;

[[nodiscard]] bool OnlyDigits(const QString &text) {
	return !text.isEmpty() && ranges::all_of(text, [](QChar ch) {
		return ch >= '0' && ch <= '9';
	});
}

[[nodiscard]] QString WesternDigits(QString text) {
	for (auto &ch : text) {
		if (const auto digit = ch.digitValue(); digit >= 0) {
			ch = QChar('0' + digit);
		}
	}
	return text;
}

// Digits with the country code or an empty string if it is not a phone.
[[nodiscard]] QString PhoneFromQuery(
		const QString &query,
		const QString &selfPhone) {
	static const auto kSeparators = QRegularExpression(u"[\\s\\-()]"_q);
	auto phone = WesternDigits(query).remove(kSeparators);
	const auto international = phone.startsWith('+')
		|| phone.startsWith(u"00"_q);
	if (phone.startsWith('+')) {
		phone = phone.mid(1);
	} else if (international) {
		phone = phone.mid(2);
	} else if (phone.startsWith('0')) {
		phone = Countries::Instance().format({
			.phone = selfPhone,
			.onlyCode = true,
		}).code + phone.mid(1);
	}
	return (OnlyDigits(phone)
		&& phone.size() >= kMinPhoneLength
		&& phone.size() <= kMaxPhoneLength)
		? phone
		: QString();
}

// Accepts plain ids and the ones from the Bot API: -123 and -100123.
[[nodiscard]] std::vector<PeerId> PeerIdsFromQuery(const QString &query) {
	const auto text = WesternDigits(query.trimmed());
	const auto negative = text.startsWith('-');
	const auto digits = negative ? text.mid(1) : text;
	if (!OnlyDigits(digits)) {
		return {};
	}
	const auto parse = [](const QString &digits) {
		const auto value = digits.toULongLong();
		return (value <= PeerId::kChatTypeMask) ? value : 0;
	};
	auto result = std::vector<PeerId>();
	const auto bare = parse(digits);
	if (bare && !negative) {
		result.push_back(peerFromUser(UserId(bare)));
		result.push_back(peerFromChannel(ChannelId(bare)));
	}
	if (bare) {
		result.push_back(peerFromChat(ChatId(bare)));
	}
	if (negative && digits.startsWith(u"100"_q)) {
		if (const auto channel = parse(digits.mid(3))) {
			result.push_back(peerFromChannel(ChannelId(channel)));
		}
	}
	return result;
}

} // namespace

PeerSearch::PeerSearch(not_null<Main::Session*> session, Type type)
: _session(session)
, _type(type) {
}

PeerSearch::~PeerSearch() {
	clear();
}

void PeerSearch::request(
		const QString &query,
		Fn<void(PeerSearchResult)> callback,
		RequestType type) {
	using namespace Dialogs;
	_query = Api::ConvertPeerSearchQuery(query);
	_callback = callback;
	if (_query.isEmpty()
		|| IsHashOrCashtagSearchQuery(_query) != HashOrCashtag::None) {
		finish(PeerSearchResult{});
		return;
	}
	auto &cache = _cache[_query];
	if (cache.peersReady && cache.sponsoredReady && cache.phoneReady) {
		finish(withLocal(cache));
		return;
	} else if (type == RequestType::CacheOnly) {
		_callback = nullptr;
		return;
	} else if (cache.requested) {
		return;
	}
	cache.requested = true;
	cache.result.query = _query;
	if (_type != Type::WithSponsored
		|| _query.size() < kMinSponsoredQueryLength) {
		cache.sponsoredReady = true;
	} else {
		requestSponsored();
	}
	const auto phone = (_type == Type::WithSponsored)
		? PhoneFromQuery(_query, _session->user()->phone())
		: QString();
	if (phone.isEmpty()) {
		cache.phoneReady = true;
	} else if (const auto user = _session->data().userByPhone(phone)) {
		cache.byPhone = user;
		cache.phoneReady = true;
	} else {
		requestByPhone(phone);
	}
	requestPeers();
}

void PeerSearch::requestPeers() {
	using Flag = MTPcontacts_Search::Flag;
	const auto flags = (_type == Type::Channels)
		? Flag::f_broadcasts
		: (_type == Type::Bots)
		? Flag::f_bots
		: Flag();
	const auto typed = (flags != Flag());
	const auto requestId = _session->api().request(MTPcontacts_Search(
		MTP_flags(flags),
		MTP_string(_query),
		MTP_int(typed ? kTypedLimit : SearchPeopleLimit)
	)).done([=](const MTPcontacts_Found &result, mtpRequestId requestId) {
		const auto &data = result.data();
		_session->data().processUsers(data.vusers());
		_session->data().processChats(data.vchats());
		auto parsed = PeerSearchResult();
		parsed.my.reserve(data.vmy_results().v.size());
		for (const auto &id : data.vmy_results().v) {
			const auto peerId = peerFromMTP(id);
			parsed.my.push_back(_session->data().peer(peerId));
		}
		parsed.peers.reserve(data.vresults().v.size());
		for (const auto &id : data.vresults().v) {
			const auto peerId = peerFromMTP(id);
			parsed.peers.push_back(_session->data().peer(peerId));
		}
		finishPeers(requestId, std::move(parsed));
	}).fail([=](const MTP::Error &error, mtpRequestId requestId) {
		finishPeers(requestId, PeerSearchResult{});
	}).send();
	_peerRequests.emplace(requestId, _query);
}

void PeerSearch::requestSponsored() {
	const auto requestId = _session->api().request(
		MTPcontacts_GetSponsoredPeers(MTP_string(_query))
	).done([=](
			const MTPcontacts_SponsoredPeers &result,
			mtpRequestId requestId) {
		result.match([&](const MTPDcontacts_sponsoredPeersEmpty &) {
			finishSponsored(requestId, PeerSearchResult{});
		}, [&](const MTPDcontacts_sponsoredPeers &data) {
			_session->data().processUsers(data.vusers());
			_session->data().processChats(data.vchats());
			auto parsed = PeerSearchResult();
			parsed.sponsored.reserve(data.vpeers().v.size());
			for (const auto &peer : data.vpeers().v) {
				const auto &data = peer.data();
				const auto peerId = peerFromMTP(data.vpeer());
				parsed.sponsored.push_back({
					.peer = _session->data().peer(peerId),
					.randomId = data.vrandom_id().v,
					.sponsorInfo = TextWithEntities::Simple(
						qs(data.vsponsor_info().value_or_empty())),
					.additionalInfo = TextWithEntities::Simple(
						qs(data.vadditional_info().value_or_empty())),
				});
			}
			finishSponsored(requestId, std::move(parsed));
		});
	}).fail([=](const MTP::Error &error, mtpRequestId requestId) {
		finishSponsored(requestId, PeerSearchResult{});
	}).send();
	_sponsoredRequests.emplace(requestId, _query);
}

void PeerSearch::requestByPhone(const QString &phone) {
	const auto requestId = _session->api().request(MTPcontacts_ResolvePhone(
		MTP_string(phone)
	)).done([=](
			const MTPcontacts_ResolvedPeer &result,
			mtpRequestId requestId) {
		const auto &data = result.data();
		_session->data().processUsers(data.vusers());
		_session->data().processChats(data.vchats());
		const auto peerId = peerFromMTP(data.vpeer());
		finishByPhone(requestId, _session->data().peerLoaded(peerId));
	}).fail([=](const MTP::Error &error, mtpRequestId requestId) {
		finishByPhone(requestId, nullptr);
	}).handleFloodErrors().send();
	_phoneRequests.emplace(requestId, _query);
}

void PeerSearch::finishPeers(
		mtpRequestId requestId,
		PeerSearchResult result) {
	const auto query = _peerRequests.take(requestId);
	Assert(query.has_value());

	auto &cache = _cache[*query];
	cache.peersReady = true;
	cache.result.my = std::move(result.my);
	cache.result.peers = std::move(result.peers);
	finishIfReady(*query);
}

void PeerSearch::finishSponsored(
		mtpRequestId requestId,
		PeerSearchResult result) {
	const auto query = _sponsoredRequests.take(requestId);
	Assert(query.has_value());

	auto &cache = _cache[*query];
	cache.sponsoredReady = true;
	cache.result.sponsored = std::move(result.sponsored);
	finishIfReady(*query);
}

void PeerSearch::finishByPhone(mtpRequestId requestId, PeerData *peer) {
	const auto query = _phoneRequests.take(requestId);
	Assert(query.has_value());

	auto &cache = _cache[*query];
	cache.phoneReady = true;
	cache.byPhone = peer;
	finishIfReady(*query);
}

void PeerSearch::finishIfReady(const QString &query) {
	const auto &cache = _cache[query];
	if (cache.peersReady
		&& cache.sponsoredReady
		&& cache.phoneReady
		&& _query == query) {
		finish(withLocal(cache));
	}
}

PeerSearchResult PeerSearch::withLocal(const CacheEntry &entry) const {
	auto result = entry.result;
	if (_type != Type::WithSponsored) {
		return result;
	}
	auto found = std::vector<not_null<PeerData*>>();
	if (const auto peer = entry.byPhone) {
		found.push_back(peer);
	}
	for (const auto id : PeerIdsFromQuery(result.query)) {
		if (const auto peer = _session->data().peerLoaded(id)) {
			found.push_back(peer);
		}
	}
	for (const auto &peer : found) {
		const auto history = _session->data().historyLoaded(peer);
		auto &list = (history && history->inChatList())
			? result.my
			: result.peers;
		if (!ranges::contains(list, peer)) {
			list.insert(begin(list), peer);
		}
	}
	return result;
}

void PeerSearch::finish(PeerSearchResult result) {
	if (const auto onstack = base::take(_callback)) {
		onstack(std::move(result));
	}
}

void PeerSearch::clear() {
	_query = QString();
	_callback = nullptr;
	_cache.clear();
	for (const auto &[requestId, query] : base::take(_peerRequests)) {
		_session->api().request(requestId).cancel();
	}
	for (const auto &[requestId, query] : base::take(_sponsoredRequests)) {
		_session->api().request(requestId).cancel();
	}
	for (const auto &[requestId, query] : base::take(_phoneRequests)) {
		_session->api().request(requestId).cancel();
	}
}

} // namespace Api
