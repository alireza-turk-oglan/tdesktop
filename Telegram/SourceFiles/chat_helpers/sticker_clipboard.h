/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class DocumentData;

namespace Main {
class Session;
} // namespace Main

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace ChatHelpers {

void AddCopyStickerAction(
	not_null<Ui::PopupMenu*> menu,
	not_null<DocumentData*> document);

// The sticker copied by the action above in the same account, if any.
[[nodiscard]] DocumentData *StickerFromMimeData(
	not_null<Main::Session*> session,
	not_null<const QMimeData*> data);

} // namespace ChatHelpers
