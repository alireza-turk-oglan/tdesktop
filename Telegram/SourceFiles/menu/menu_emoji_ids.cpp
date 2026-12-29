/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_emoji_ids.h"

#include "core/ui_integration.h"
#include "data/data_document.h"
#include "data/data_groups.h"
#include "data/data_session.h"
#include "data/stickers/data_custom_emoji.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "ui/fork_options.h"
#include "ui/layers/show.h"
#include "ui/text/text_entity.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/menu/menu_action.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_menu_icons.h"

namespace Menu {
namespace {

[[nodiscard]] std::vector<DocumentId> CollectEmojiIds(
		not_null<HistoryItem*> item) {
	auto result = std::vector<DocumentId>();
	const auto owner = &item->history()->owner();
	for (const auto &id : owner->itemOrItsGroup(item)) {
		const auto part = owner->message(id);
		if (!part) {
			continue;
		}
		for (const auto &entity : part->originalText().entities) {
			if (entity.type() != EntityType::CustomEmoji) {
				continue;
			}
			const auto id = Data::ParseCustomEmojiData(entity.data());
			if (id && !ranges::contains(result, id)) {
				result.push_back(id);
			}
		}
	}
	return result;
}

[[nodiscard]] Fn<void()> CopyCallback(
		std::shared_ptr<Ui::Show> show,
		const QString &text) {
	return [=] {
		TextUtilities::SetClipboardText(TextForMimeData::Simple(text));
		show->showToast(tr::lng_text_copied(tr::now));
	};
}

} // namespace

void AddCopyEmojiIdsAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<HistoryItem*> item,
		not_null<Window::SessionController*> controller) {
	if (!Fork::Enabled(Fork::Option::CopyEmojiId)) {
		return;
	}
	const auto list = CollectEmojiIds(item);
	if (list.empty()) {
		return;
	}
	const auto copy = [=](const QString &text) {
		return CopyCallback(controller->uiShow(), text);
	};
	if (list.size() == 1) {
		menu->addAction(
			tr::lng_context_copy_emoji_id(tr::now),
			copy(QString::number(list.front())),
			&st::menuIconEmoji);
		return;
	}
	const auto submenu = menu->ensureSubmenu(
		menu->addAction(
			tr::lng_context_copy_emoji_id(tr::now),
			Fn<void()>(),
			&st::menuIconEmoji),
		st::popupMenuWithIcons);
	auto all = QStringList();
	for (const auto documentId : list) {
		const auto id = QString::number(documentId);
		auto action = base::make_unique_q<Ui::Menu::Action>(
			submenu->menu(),
			submenu->st().menu,
			id,
			copy(id),
			&st::menuIconCopy,
			&st::menuIconCopy);
		action->setMarkedText(
			Data::SingleCustomEmoji(documentId),
			id,
			Core::TextContext({
				.session = &item->history()->session(),
				.repaint = [raw = action.get()] { raw->update(); },
			}));
		submenu->addAction(std::move(action));
		all.push_back(id);
	}
	submenu->addSeparator();
	submenu->addAction(
		tr::lng_message_details_copy_all(tr::now),
		copy(all.join('\n')),
		&st::menuIconCopy);
}

void AddCopyEmojiIdAction(
		const Ui::Menu::MenuCallback &addAction,
		std::shared_ptr<Ui::Show> show,
		not_null<DocumentData*> document,
		const style::icon *icon) {
	if (!Fork::Enabled(Fork::Option::CopyEmojiId)) {
		return;
	}
	addAction(
		tr::lng_context_copy_emoji_id(tr::now),
		CopyCallback(std::move(show), QString::number(document->id)),
		icon);
}

} // namespace Menu
