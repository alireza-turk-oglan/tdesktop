/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/copy_text_part_box.h"

#include "core/ui_integration.h"
#include "history/history_item.h"
#include "history/history_item_saving.h"
#include "history/history_item_text.h"
#include "iv/iv_rich_page.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/layers/generic_box.h"
#include "ui/text/text_entity.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/fork_options.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"

#include <QtGui/QKeyEvent>

namespace {

class SelectableLabel final : public Ui::FlatLabel {
public:
	using FlatLabel::FlatLabel;

	// Returns false if nothing is selected.
	bool copySelected() {
		auto event = QKeyEvent(
			QEvent::KeyPress,
			Qt::Key_Copy,
			Qt::NoModifier);
		keyPressEvent(&event);
		return event.isAccepted();
	}

};

[[nodiscard]] QChar WithEnglishDigit(QChar ch) {
	const auto code = ch.unicode();
	if (code >= 0x0660 && code <= 0x0669) { // Arabic.
		return QChar('0' + (code - 0x0660));
	} else if (code >= 0x06F0 && code <= 0x06F9) { // Persian.
		return QChar('0' + (code - 0x06F0));
	} else if (code == 0x066B) { // Decimal separator.
		return '.';
	} else if (code == 0x066C) { // Thousands separator.
		return ',';
	}
	return ch;
}

void ReplaceDigits(TextWithEntities &text) {
	const auto original = text.text;
	for (auto &ch : text.text) {
		ch = WithEnglishDigit(ch);
	}
	for (const auto &entity : text.entities) {
		// Another digit in a link would open another page.
		if (entity.type() == EntityType::Url
			|| entity.type() == EntityType::Email) {
			text.text.replace(
				entity.offset(),
				entity.length(),
				original.mid(entity.offset(), entity.length()));
		}
	}
}

[[nodiscard]] TextWithEntities ItemText(not_null<HistoryItem*> item) {
	if (!item->computeUnavailableReason().isEmpty()) {
		return {};
	} else if (const auto page = item->translatedRichPage()) {
		return Iv::FlattenRichPageToSimpleText(*page);
	}
	return HistoryItemText(item).rich;
}

[[nodiscard]] TextWithEntities CollectText(
		not_null<Main::Session*> session,
		const MessageIdsList &ids) {
	auto result = TextWithEntities();
	for (const auto &item : ResolveItemsForSaving(session, ids)) {
		auto text = ItemText(item);
		if (text.empty()) {
			continue;
		} else if (!result.empty()) {
			result.append(u"\n\n"_q);
		}
		result.append(std::move(text));
	}
	ReplaceDigits(result);

	// A selection can't be started on a link, such as a phone number.
	return Ui::Text::Filtered(result, {
		EntityType::Bold,
		EntityType::Semibold,
		EntityType::Italic,
		EntityType::Underline,
		EntityType::StrikeOut,
		EntityType::Subscript,
		EntityType::Superscript,
		EntityType::Marked,
		EntityType::Spoiler,
		EntityType::Pre,
		EntityType::Blockquote,
		EntityType::CustomEmoji,
	});
}

void CopyTextPartBox(
		not_null<Ui::GenericBox*> box,
		not_null<Main::Session*> session,
		const TextWithEntities &text) {
	box->setTitle(tr::lng_context_copy_text_part());
	box->setWidth(st::boxWideWidth);
	const auto label = box->addRow(
		object_ptr<SelectableLabel>(box, st::boxLabel));
	label->setSelectable(true);
	label->setMarkedText(text, Core::TextContext({ .session = session }));

	box->addButton(tr::lng_message_json_copy(), [=] {
		if (!label->copySelected()) {
			TextUtilities::SetClipboardText(TextForMimeData::Rich(
				base::duplicate(text)));
		}
		box->uiShow()->showToast(tr::lng_text_copied(tr::now));
	});
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });
}

} // namespace

void AddCopyTextPartAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<Window::SessionController*> controller,
		const MessageIdsList &ids) {
	if (!Fork::Enabled(Fork::Option::CopyTextPart)) {
		return;
	}
	const auto session = &controller->session();
	if (CollectText(session, ids).empty()) {
		return;
	}
	menu->addAction(tr::lng_context_copy_text_part(tr::now), [=] {
		const auto text = CollectText(session, ids);
		if (!text.empty()) {
			controller->show(Box(CopyTextPartBox, session, text));
		}
	}, &st::menuIconSelect);
}
