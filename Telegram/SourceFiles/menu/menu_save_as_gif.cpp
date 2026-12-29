/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_save_as_gif.h"

#include "core/application.h"
#include "core/file_utilities.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "ffmpeg/ffmpeg_frame_generator.h"
#include "history/history_item.h"
#include "history/history_item_saving.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "media/gif_writer.h"
#include "ui/fork_options.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_menu_icons.h"

#include <QtCore/QSaveFile>

namespace Menu {
namespace {

constexpr auto kMaxSide = 640;
constexpr auto kMinFrameDuration = crl::time(25);

[[nodiscard]] QSize GifSize(QSize original) {
	return (std::max(original.width(), original.height()) > kMaxSide)
		? original.scaled(
			kMaxSide,
			kMaxSide,
			Qt::KeepAspectRatio).expandedTo({ 1, 1 })
		: original;
}

[[nodiscard]] bool WriteGif(
		FFmpeg::FrameGenerator &generator,
		QSize size,
		const QString &path) {
	auto file = QSaveFile(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	auto writer = Media::GifWriter(&file, size);
	auto pending = QImage();
	auto started = crl::time();
	auto position = crl::time();
	const auto writePending = [&] {
		const auto rounded = [](crl::time time) {
			return int((time + 5) / 10);
		};
		return writer.add(
			std::move(pending),
			std::max(rounded(position) - rounded(started), 2));
	};
	while (true) {
		auto frame = generator.renderNext(QImage(), size);
		if (frame.image.isNull()) {
			break;
		}
		if (pending.isNull() || position - started >= kMinFrameDuration) {
			if (!pending.isNull() && !writePending()) {
				return false;
			}
			pending = std::move(frame.image);
			started = position;
		}
		position += std::max(frame.duration, crl::time());
		if (frame.last) {
			break;
		}
	}
	return !pending.isNull()
		&& writePending()
		&& writer.finish()
		&& file.commit();
}

void SaveLoaded(
		std::shared_ptr<Main::SessionShow> show,
		not_null<DocumentData*> document,
		const QByteArray &bytes,
		const QString &path) {
	const auto size = GifSize(document->dimensions);
	const auto from = document->filepath(true);
	crl::async([=] {
		auto generator = bytes.isEmpty()
			? std::make_unique<FFmpeg::FrameGenerator>(from)
			: std::make_unique<FFmpeg::FrameGenerator>(bytes);
		const auto saved = !size.isEmpty()
			&& WriteGif(*generator, size, path);
		crl::on_main([=] {
			show->showToast(saved
				? tr::lng_save_as_gif_done(tr::now)
				: tr::lng_save_as_gif_failed(tr::now));
		});
	});
}

void LoadAndSave(
		std::shared_ptr<Main::SessionShow> show,
		not_null<DocumentData*> document,
		FullMsgId itemId,
		const QString &path) {
	show->showToast(tr::lng_save_as_gif_progress(tr::now));

	const auto media = document->createMediaView();
	if (!media->loaded(true)) {
		document->save(itemId, QString());
	}
	const auto session = &document->session();
	rpl::single(rpl::empty) | rpl::then(
		session->downloaderTaskFinished()
	) | rpl::filter([=] {
		return media->loaded(true) || !document->loading();
	}) | rpl::take(1) | rpl::on_next([=] {
		if (media->loaded(true)) {
			SaveLoaded(show, document, media->bytes(), path);
		} else {
			show->showToast(tr::lng_save_as_gif_failed(tr::now));
		}
	}, session->lifetime());
}

} // namespace

void AddSaveAsGifAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item,
		not_null<DocumentData*> document) {
	if (!document->isGifv()
		|| !Fork::Enabled(Fork::Option::SaveAsGif)
		|| !AllowsContentSaving(item)) {
		return;
	}
	const auto show = controller->uiShow();
	const auto itemId = item->fullId();
	menu->addAction(tr::lng_context_save_as_gif(tr::now), [=] {
		FileDialog::GetWritePath(
			Core::App().getFileDialogParent(),
			tr::lng_context_save_as_gif(tr::now),
			u"GIF Image (*.gif);;"_q + FileDialog::AllFilesFilter(),
			filedialogDefaultName(u"gif"_q, u".gif"_q),
			crl::guard(&document->session(), [=](const QString &path) {
				if (!path.isEmpty()) {
					LoadAndSave(show, document, itemId, path);
				}
			}));
	}, &st::menuIconDownload);
}

} // namespace Menu
