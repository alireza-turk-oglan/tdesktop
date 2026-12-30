/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtGui/QBrush>
#include <QtGui/QImage>

class QPainter;

// Painting messages to an image that has more pixels than the screen.
// Images are normally cached in the pixel ratio of the screen, so the code
// that prepares them asks here for the ratio. Main thread only.
namespace Fork {

class ExportScope final {
public:
	// Gives a square image for a reaction emoji, or a null one.
	using ReactionImage = Fn<QImage(const QString &emoji)>;

	ExportScope(int ratio, ReactionImage reactionImage);
	ExportScope(const ExportScope &other) = delete;
	ExportScope &operator=(const ExportScope &other) = delete;
	~ExportScope();

};

[[nodiscard]] bool Exporting();

// The ratio of the export or, if there is none now, of the screen.
[[nodiscard]] int PaintRatio();

// How many times the export ratio is larger than that of the screen.
[[nodiscard]] float64 ExportScale();

[[nodiscard]] QImage ExportReactionImage(const QString &emoji);

// Index is one of Images::kTopLeft and others.
void PaintExportCorner(
	QPainter &p,
	int x,
	int y,
	int radius,
	int index,
	const QBrush &brush);

// Text paints emoji from sprites made for the screen. This finds where
// the paint callback draws them and puts the large ones there instead.
void RepaintExportEmoji(QImage &image, Fn<void(QPainter&)> paint);

} // namespace Fork
