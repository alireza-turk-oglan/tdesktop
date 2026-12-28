/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_search_selected.h"

#include "data/data_forum_topic.h"
#include "data/data_session.h"
#include "dialogs/dialogs_key.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/fork_options.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_menu_icons.h"

namespace Menu {
namespace {

constexpr auto kMaxQueryLength = 256;

} // namespace

void AddSearchSelectedAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<HistoryItem*> item,
		const QString &text,
		not_null<Window::SessionController*> controller) {
	const auto query = text.simplified().left(kMaxQueryLength).trimmed();
	if (query.isEmpty() || !Fork::Enabled(Fork::Option::SearchSelected)) {
		return;
	}
	const auto itemId = item->fullId();
	menu->addAction(tr::lng_context_search_selected(tr::now), [=] {
		const auto item = controller->session().data().message(itemId);
		if (!item) {
			return;
		}
		const auto topic = item->topic();
		controller->searchMessages(
			query,
			topic ? Dialogs::Key(topic) : Dialogs::Key(item->history()));
	}, &st::menuIconSearch);
}

} // namespace Menu
