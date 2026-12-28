/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "history/history_item_saving.h"

#include "data/data_groups.h"
#include "data/data_messages.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"

bool AllowsContentSaving(not_null<const HistoryItem*> item) {
	return item->isRegular(); // && !item->forbidsSaving() && item->history()->peer->allowsForwarding();
}

HistoryItemsList ResolveItemsForSaving(
		not_null<Main::Session*> session,
		const MessageIdsList &ids) {
	auto result = HistoryItemsList();
	const auto add = [&](not_null<HistoryItem*> item) {
		if (!ranges::contains(result, item)) {
			result.push_back(item);
		}
	};
	for (const auto &id : ids) {
		const auto item = session->data().message(id);
		if (!item) {
			continue;
		} else if (const auto group = session->data().groups().find(item)) {
			for (const auto &part : group->items) {
				add(part);
			}
		} else {
			add(item);
		}
	}
	const auto allowed = [](not_null<HistoryItem*> item) {
		return !item->isService()
			&& !item->isSponsored()
			&& AllowsContentSaving(item);
	};
	if (!ranges::all_of(result, allowed)) {
		return {};
	}
	ranges::sort(result, ranges::less(), &HistoryItem::position);
	return result;
}
