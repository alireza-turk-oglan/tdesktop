/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "history/history_item_saving.h"

#include "data/data_peer.h"
#include "history/history.h"
#include "history/history_item.h"

bool AllowsContentSaving(not_null<const HistoryItem*> item) {
	return item->isRegular(); // && !item->forbidsSaving() && item->history()->peer->allowsForwarding();
}
