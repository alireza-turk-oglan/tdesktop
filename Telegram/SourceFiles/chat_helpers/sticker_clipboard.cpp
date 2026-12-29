/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "chat_helpers/sticker_clipboard.h"

#include "data/data_document.h"
#include "data/data_session.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/fork_options.h"
#include "ui/widgets/popup_menu.h"
#include "styles/style_menu_icons.h"

#include <QtCore/QMimeData>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace ChatHelpers {
namespace {

[[nodiscard]] QString StickerMimeType() {
	return u"application/x-td-fork-sticker"_q;
}

} // namespace

void AddCopyStickerAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<DocumentData*> document) {
	if (!document->sticker()
		|| !Fork::Enabled(Fork::Option::CopySticker)) {
		return;
	}
	const auto content = QByteArray::number(
		quint64(document->session().uniqueId())
	) + ':' + QByteArray::number(quint64(document->id));
	menu->addAction(tr::lng_context_copy_sticker(tr::now), [=] {
		auto data = std::make_unique<QMimeData>();
		data->setData(StickerMimeType(), content);
		QGuiApplication::clipboard()->setMimeData(data.release());
	}, &st::menuIconCopy);
}

DocumentData *StickerFromMimeData(
		not_null<Main::Session*> session,
		not_null<const QMimeData*> data) {
	const auto parts = data->data(StickerMimeType()).split(':');
	if (parts.size() != 2 || parts[0].toULongLong() != session->uniqueId()) {
		return nullptr;
	}
	const auto id = DocumentId(parts[1].toULongLong());
	const auto document = id ? session->data().document(id).get() : nullptr;
	return (document && document->sticker()) ? document : nullptr;
}

} // namespace ChatHelpers
