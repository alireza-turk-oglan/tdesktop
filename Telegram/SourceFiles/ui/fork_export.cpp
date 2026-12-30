/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/fork_export.h"

#include "ui/emoji_config.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"

#include <QtGui/QPaintDevice>
#include <QtGui/QPaintEngine>
#include <QtGui/QPainterPath>

namespace Fork {
namespace {

int ExportRatio = 0;
ExportScope::ReactionImage ExportReactions;

struct EmojiPlace {
	EmojiPtr emoji = nullptr;
	QRect rect;
};

// Paints nothing, only remembers the emoji.
class EmojiFinder final : public QPaintEngine {
public:
	EmojiFinder() : QPaintEngine(QPaintEngine::AllFeatures) {
	}

	void learnSprites();
	[[nodiscard]] std::vector<EmojiPlace> takePlaces() {
		return base::take(_places);
	}

	bool begin(QPaintDevice *device) override {
		_transform = QTransform();
		_opacity = 1.;
		return true;
	}
	bool end() override {
		return true;
	}
	void updateState(const QPaintEngineState &state) override {
		const auto flags = state.state();
		if (flags & DirtyTransform) {
			_transform = state.transform();
		}
		if (flags & DirtyOpacity) {
			_opacity = state.opacity();
		}
	}
	void drawPixmap(
		const QRectF &rect,
		const QPixmap &pixmap,
		const QRectF &source) override;
	void drawImage(
		const QRectF &rect,
		const QImage &image,
		const QRectF &source,
		Qt::ImageConversionFlags flags) override {
	}
	void drawTiledPixmap(
		const QRectF &rect,
		const QPixmap &pixmap,
		const QPointF &position) override {
	}
	void drawTextItem(const QPointF &p, const QTextItem &item) override {
	}
	void drawPath(const QPainterPath &path) override {
	}
	void drawPolygon(
		const QPointF *points,
		int count,
		PolygonDrawMode mode) override {
	}
	void drawPolygon(
		const QPoint *points,
		int count,
		PolygonDrawMode mode) override {
	}
	Type type() const override {
		return QPaintEngine::User;
	}

private:
	base::flat_map<qint64, int> _sprites;
	std::vector<EmojiPlace> _places;
	QTransform _transform;
	float64 _opacity = 1.;
	int _learning = -1;

};

class EmojiFinderDevice final : public QPaintDevice {
public:
	EmojiFinderDevice(QSize size, int ratio) : _size(size), _ratio(ratio) {
	}

	[[nodiscard]] EmojiFinder &finder() {
		return _finder;
	}

	QPaintEngine *paintEngine() const override {
		return &_finder;
	}

protected:
	int metric(PaintDeviceMetric metric) const override {
		switch (metric) {
		case PdmWidth: return _size.width();
		case PdmHeight: return _size.height();
		case PdmWidthMM: return _size.width() * 254 / 960;
		case PdmHeightMM: return _size.height() * 254 / 960;
		case PdmNumColors: return 0;
		case PdmDepth: return 32;
		case PdmDpiX:
		case PdmDpiY:
		case PdmPhysicalDpiX:
		case PdmPhysicalDpiY: return 96;
		case PdmDevicePixelRatio: return _ratio;
		case PdmDevicePixelRatioScaled:
			return int(_ratio * devicePixelRatioFScale());
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
		case PdmDevicePixelRatioF_EncodedA:
		case PdmDevicePixelRatioF_EncodedB:
			return encodeMetricF(metric, _ratio);
#endif // Qt >= 6.8.0
		default: return QPaintDevice::metric(metric);
		}
	}

private:
	const QSize _size;
	const int _ratio = 1;
	mutable EmojiFinder _finder;

};

void EmojiFinder::drawPixmap(
		const QRectF &rect,
		const QPixmap &pixmap,
		const QRectF &source) {
	if (_learning >= 0) {
		_sprites.emplace(pixmap.cacheKey(), _learning);
		return;
	}
	const auto i = _sprites.find(pixmap.cacheKey());
	if (i == std::end(_sprites)
		|| _opacity < 1.
		|| _transform.type() > QTransform::TxScale
		|| source.width() < 1.) {
		return;
	}
	const auto painter = this->painter();
	if (painter->hasClipping()
		&& !painter->clipBoundingRect().contains(rect)) {
		return;
	}
	const auto column = int(base::SafeRound(source.x() / source.width()));
	const auto row = int(base::SafeRound(source.y() / source.height()));
	const auto index = (i->second << 9) | (row << 5) | column;
	if (const auto emoji = Ui::Emoji::internal::ByIndex(index)) {
		_places.push_back({ emoji, _transform.mapRect(rect).toRect() });
	}
}

void EmojiFinder::learnSprites() {
	auto device = EmojiFinderDevice(QSize(1, 1), 1);
	auto &finder = device.finder();
	auto p = QPainter(&device);
	const auto size = Ui::Emoji::GetSizeNormal();
	for (auto i = 0; ; ++i) {
		const auto emoji = Ui::Emoji::internal::ByIndex(i << 9);
		if (!emoji) {
			break;
		}
		finder._learning = i;
		Ui::Emoji::Draw(p, emoji, size, 0, 0);
	}
	p.end();
	_sprites = base::take(finder._sprites);
}

// Paints over the small emoji with what is on the left and on the right.
void ClearPlace(QImage &image, QRect rect) {
	const auto left = std::max(rect.x() - 1, 0);
	const auto right = std::min(rect.x() + rect.width(), image.width() - 1);
	const auto width = right - left;
	const auto top = std::max(rect.y(), 0);
	const auto bottom = std::min(rect.y() + rect.height(), image.height());
	for (auto y = top; y < bottom; ++y) {
		const auto line = reinterpret_cast<QRgb*>(image.scanLine(y));
		const auto a = line[left];
		const auto b = line[right];
		const auto mix = [&](int from, int till, int x) {
			return (from * (width - x) + till * x) / width;
		};
		for (auto x = 1; x < width; ++x) {
			line[left + x] = (a == b) ? a : qRgba(
				mix(qRed(a), qRed(b), x),
				mix(qGreen(a), qGreen(b), x),
				mix(qBlue(a), qBlue(b), x),
				mix(qAlpha(a), qAlpha(b), x));
		}
	}
}

} // namespace

ExportScope::ExportScope(int ratio, ReactionImage reactionImage) {
	Expects(!ExportRatio);
	Expects(ratio > 0);

	ExportRatio = ratio;
	ExportReactions = std::move(reactionImage);
}

ExportScope::~ExportScope() {
	ExportRatio = 0;
	ExportReactions = nullptr;
}

bool Exporting() {
	return (ExportRatio > style::DevicePixelRatio());
}

int PaintRatio() {
	return std::max(ExportRatio, style::DevicePixelRatio());
}

float64 ExportScale() {
	return PaintRatio() / float64(style::DevicePixelRatio());
}

QImage ExportReactionImage(const QString &emoji) {
	return (Exporting() && ExportReactions && !emoji.isEmpty())
		? ExportReactions(emoji)
		: QImage();
}

void PaintExportCorner(
		QPainter &p,
		int x,
		int y,
		int radius,
		int index,
		const QBrush &brush) {
	const auto right = (index == Images::kTopRight)
		|| (index == Images::kBottomRight);
	const auto bottom = (index == Images::kBottomLeft)
		|| (index == Images::kBottomRight);
	const auto circle = QRect(
		x - (right ? radius : 0),
		y - (bottom ? radius : 0),
		2 * radius,
		2 * radius);
	const auto angle = right ? (bottom ? 270 : 0) : (bottom ? 180 : 90);
	auto path = QPainterPath();
	path.moveTo(
		circle.x() + radius,
		circle.y() + radius);
	path.arcTo(circle, angle, 90);
	path.closeSubpath();

	auto hq = PainterHighQualityEnabler(p);
	p.fillPath(path, brush);
}

void RepaintExportEmoji(QImage &image, Fn<void(QPainter&)> paint) {
	Expects(image.format() == QImage::Format_ARGB32_Premultiplied);

	const auto ratio = int(image.devicePixelRatio());
	auto device = EmojiFinderDevice(image.size() / ratio, ratio);
	device.finder().learnSprites();
	{
		auto p = QPainter(&device);
		paint(p);
	}
	auto places = device.finder().takePlaces();
	const auto full = QRect(QPoint(), image.size());
	places.erase(ranges::remove_if(places, [&](const EmojiPlace &place) {
		return !full.contains(place.rect);
	}), end(places));
	if (places.empty()) {
		return;
	}

	auto sprites = base::flat_map<int, QImage>();
	for (const auto &place : places) {
		const auto index = place.emoji->sprite();
		if (!sprites.contains(index)) {
			const auto loader = Ui::Emoji::SourceSpriteLoader(index);
			auto sprite = loader ? loader() : QImage();
			if (sprite.isNull()) {
				return;
			}
			sprites.emplace(index, std::move(sprite));
		}
	}

	image.setDevicePixelRatio(1.);
	for (const auto &place : places) {
		ClearPlace(image, place.rect);
	}
	{
		auto p = QPainter(&image);
		auto hq = PainterHighQualityEnabler(p);
		for (const auto &[emoji, rect] : places) {
			p.drawImage(rect, sprites[emoji->sprite()].copy(
				Ui::Emoji::SourceSpriteRect(emoji)));
		}
	}
	image.setDevicePixelRatio(ratio);
}

} // namespace Fork
