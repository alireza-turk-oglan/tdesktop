/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtCore/QIODevice>
#include <QtGui/QImage>

namespace Media {

// Writes an animated GIF that repeats forever.
class GifWriter final {
public:
	GifWriter(not_null<QIODevice*> device, QSize size);

	// The delay is in hundredths of a second.
	[[nodiscard]] bool add(QImage frame, int delay);
	[[nodiscard]] bool finish();

private:
	[[nodiscard]] QRect changedRect(const QImage &frame) const;
	[[nodiscard]] bool write(const QByteArray &bytes);

	const not_null<QIODevice*> _device;
	const QSize _size;
	QImage _shown;

};

} // namespace Media
