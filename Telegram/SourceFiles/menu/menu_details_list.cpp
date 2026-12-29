/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_details_list.h"

#include "base/unixtime.h"
#include "data/data_message_api_fields.h"
#include "data/data_peer.h"
#include "data/data_peer_values.h"
#include "lang/lang_jalali.h"
#include "lang/lang_tag.h"
#include "ui/text/format_values.h"
#include "ui/text/text_entity.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_chat.h"
#include "styles/style_menu_icons.h"

namespace Menu {
namespace {

[[nodiscard]] QString FormatApiField(const Data::ApiField &field) {
	switch (field.type) {
	case Data::ApiFieldType::Date:
		return FormatDetailsDate(field.value.toInt());
	case Data::ApiFieldType::Size:
		return Ui::FormatSizeText(field.value.toLongLong());
	}
	return QString();
}

} // namespace

void Details::add(const tr::phrase<> &label, const QString &value) {
	if (!value.isEmpty()) {
		_list.push_back({ label(tr::now), value });
	}
}

void Details::add(std::vector<Data::ApiField> &&fields) {
	for (const auto &field : fields) {
		_list.push_back({
			field.name,
			field.value,
			FormatApiField(field),
		});
	}
}

void Details::addCount(const tr::phrase<> &label, int count) {
	if (count > 0) {
		add(label, Lang::FormatCountDecimal(count));
	}
}

void Details::addPeer(
		const tr::phrase<> &label,
		const tr::phrase<> &idLabel,
		not_null<PeerData*> peer) {
	add(label, peer->name());
	add(idLabel, Data::BotApiPeerId(peer));
}

QString FormatDetailsDate(TimeId date) {
	const auto parsed = base::unixtime::parse(date);
	return langDateShort(parsed.date())
		+ ' '
		+ parsed.time().toString(u"HH:mm:ss"_q);
}

QString FormatDetailsUsername(not_null<PeerData*> peer) {
	const auto username = peer->username();
	return username.isEmpty() ? QString() : ('@' + username);
}

void FillDetailsSubmenu(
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

} // namespace Menu
