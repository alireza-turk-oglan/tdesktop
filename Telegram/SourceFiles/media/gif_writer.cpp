/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "media/gif_writer.h"

#include <array>
#include <vector>

namespace Media {
namespace {

constexpr auto kTransparent = 255;
constexpr auto kMaxColors = 255;
constexpr auto kChannelBits = 5;
constexpr auto kCellsCount = 1 << (3 * kChannelBits);
constexpr auto kSameThreshold = 10;
constexpr auto kCodeSize = 8;
constexpr auto kMaxCodes = 4096;
constexpr auto kHashSize = 1 << 14;

struct Cell {
	uint32 count = 0;
	uint64 red = 0;
	uint64 green = 0;
	uint64 blue = 0;
	uint8 color = 0;
};

struct Box {
	int from = 0;
	int till = 0;
	int shift = 0;
	uint64 weight = 0;
};

void AppendShort(QByteArray &to, int value) {
	to.append(char(value & 0xFF));
	to.append(char((value >> 8) & 0xFF));
}

[[nodiscard]] int CellIndex(QRgb color) {
	constexpr auto kDrop = 8 - kChannelBits;
	return ((qRed(color) >> kDrop) << (2 * kChannelBits))
		| ((qGreen(color) >> kDrop) << kChannelBits)
		| (qBlue(color) >> kDrop);
}

[[nodiscard]] int CellChannel(int index, int shift) {
	return (index >> shift) & ((1 << kChannelBits) - 1);
}

[[nodiscard]] bool IsSame(QRgb a, QRgb b) {
	return std::abs(qRed(a) - qRed(b)) <= kSameThreshold
		&& std::abs(qGreen(a) - qGreen(b)) <= kSameThreshold
		&& std::abs(qBlue(a) - qBlue(b)) <= kSameThreshold;
}

// Hides the color steps in smooth gradients.
[[nodiscard]] QRgb Dither(QRgb color, int x, int y) {
	static constexpr int kMatrix[4][4] = {
		{ -4, 0, -3, 1 },
		{ 2, -2, 3, -1 },
		{ -3, 1, -4, 0 },
		{ 3, -1, 2, -2 },
	};
	const auto add = kMatrix[y & 3][x & 3];
	const auto channel = [&](int value) {
		return std::clamp(value + add, 0, 255);
	};
	return qRgb(
		channel(qRed(color)),
		channel(qGreen(color)),
		channel(qBlue(color)));
}

[[nodiscard]] Box MakeBox(
		const std::vector<int> &used,
		const std::vector<Cell> &cells,
		int from,
		int till) {
	auto result = Box{ .from = from, .till = till };
	auto count = uint64(0);
	for (auto i = from; i != till; ++i) {
		count += cells[used[i]].count;
	}
	auto longest = 0;
	for (const auto shift : { 2 * kChannelBits, kChannelBits, 0 }) {
		auto min = 1 << kChannelBits;
		auto max = 0;
		for (auto i = from; i != till; ++i) {
			const auto value = CellChannel(used[i], shift);
			min = std::min(min, value);
			max = std::max(max, value);
		}
		if (max - min > longest) {
			longest = max - min;
			result.shift = shift;
		}
	}
	result.weight = count * longest;
	return result;
}

// Splits the colors by the median cut and returns the palette. Each cell gets
// the index of its color.
[[nodiscard]] std::vector<QRgb> MakePalette(std::vector<Cell> &cells) {
	auto used = std::vector<int>();
	for (auto i = 0; i != kCellsCount; ++i) {
		if (cells[i].count) {
			used.push_back(i);
		}
	}
	auto boxes = std::vector<Box>();
	if (!used.empty()) {
		boxes.push_back(MakeBox(used, cells, 0, int(used.size())));
	}
	while (!boxes.empty() && boxes.size() < kMaxColors) {
		const auto i = ranges::max_element(boxes, ranges::less(), &Box::weight);
		if (!i->weight) {
			break;
		}
		const auto box = *i;
		std::sort(
			begin(used) + box.from,
			begin(used) + box.till,
			[&](int a, int b) {
				return CellChannel(a, box.shift) < CellChannel(b, box.shift);
			});
		auto total = uint64(0);
		for (auto j = box.from; j != box.till; ++j) {
			total += cells[used[j]].count;
		}
		auto middle = box.from + 1;
		auto passed = uint64(cells[used[box.from]].count);
		while (middle + 1 < box.till && passed * 2 < total) {
			passed += cells[used[middle++]].count;
		}
		*i = MakeBox(used, cells, box.from, middle);
		boxes.push_back(MakeBox(used, cells, middle, box.till));
	}
	auto result = std::vector<QRgb>();
	for (const auto &box : boxes) {
		auto sum = Cell();
		for (auto i = box.from; i != box.till; ++i) {
			auto &cell = cells[used[i]];
			sum.count += cell.count;
			sum.red += cell.red;
			sum.green += cell.green;
			sum.blue += cell.blue;
			cell.color = uint8(result.size());
		}
		result.push_back(qRgb(
			int(sum.red / sum.count),
			int(sum.green / sum.count),
			int(sum.blue / sum.count)));
	}
	return result;
}

class LzwPacker final {
public:
	explicit LzwPacker(QByteArray &to)
	: _to(to)
	, _keys(kHashSize, -1)
	, _codes(kHashSize) {
	}

	void pack(const std::vector<uint8> &pixels) {
		_to.append(char(kCodeSize));
		reset();
		auto current = int(pixels.front());
		for (auto i = size_t(1); i != pixels.size(); ++i) {
			const auto pixel = int(pixels[i]);
			const auto key = (current << 8) | pixel;
			const auto slot = find(key);
			if (_keys[slot] == key) {
				current = _codes[slot];
				continue;
			}
			put(current);
			if (_next < kMaxCodes) {
				_keys[slot] = key;
				_codes[slot] = _next;
				if (_next++ == (1 << _bits)) {
					++_bits;
				}
			} else {
				reset();
			}
			current = pixel;
		}
		put(current);
		// A decoder may have added the last code and widened by now.
		if (_next < kMaxCodes && _next == (1 << _bits)) {
			++_bits;
		}
		put(kEnd);
		if (_filled) {
			byte();
		}
		flushBlock();
		_to.append(char(0));
	}

private:
	static constexpr auto kClear = 1 << kCodeSize;
	static constexpr auto kEnd = kClear + 1;

	[[nodiscard]] int find(int key) const {
		auto slot = int((uint32(key) * 2654435761U) >> (32 - 14));
		while (_keys[slot] != -1 && _keys[slot] != key) {
			slot = (slot + 1) & (kHashSize - 1);
		}
		return slot;
	}

	void reset() {
		if (!_bits) {
			_bits = kCodeSize + 1;
		}
		put(kClear);
		ranges::fill(_keys, -1);
		_bits = kCodeSize + 1;
		_next = kEnd + 1;
	}

	void put(int code) {
		_buffer |= uint32(code) << _filled;
		_filled += _bits;
		while (_filled >= 8) {
			byte();
		}
	}

	void byte() {
		_block.append(char(_buffer & 0xFF));
		_buffer >>= 8;
		_filled = std::max(_filled - 8, 0);
		if (_block.size() == 255) {
			flushBlock();
		}
	}

	void flushBlock() {
		if (!_block.isEmpty()) {
			_to.append(char(_block.size()));
			_to.append(_block);
			_block.clear();
		}
	}

	QByteArray &_to;
	QByteArray _block;
	std::vector<int> _keys;
	std::vector<int> _codes;
	uint32 _buffer = 0;
	int _filled = 0;
	int _bits = 0;
	int _next = 0;

};

} // namespace

GifWriter::GifWriter(not_null<QIODevice*> device, QSize size)
: _device(device)
, _size(size) {
}

QRect GifWriter::changedRect(const QImage &frame) const {
	if (_shown.isNull()) {
		return QRect(QPoint(), _size);
	}
	auto left = _size.width();
	auto top = _size.height();
	auto right = -1;
	auto bottom = -1;
	for (auto y = 0; y != _size.height(); ++y) {
		const auto now = reinterpret_cast<const QRgb*>(frame.constScanLine(y));
		const auto was = reinterpret_cast<const QRgb*>(
			_shown.constScanLine(y));
		for (auto x = 0; x != _size.width(); ++x) {
			if (!IsSame(now[x], was[x])) {
				left = std::min(left, x);
				right = std::max(right, x);
				top = std::min(top, y);
				bottom = y;
			}
		}
	}
	return (right < 0)
		? QRect(0, 0, 1, 1)
		: QRect(QPoint(left, top), QPoint(right, bottom));
}

bool GifWriter::add(QImage frame, int delay) {
	if (_size.isEmpty() || frame.size() != _size) {
		return false;
	}
	frame = std::move(frame).convertToFormat(QImage::Format_RGB32);
	const auto first = _shown.isNull();
	const auto rect = changedRect(frame);
	const auto skip = [&](int x, QRgb now, const QRgb *was) {
		return !first && IsSame(now, was[x]);
	};

	auto bytes = QByteArray();
	if (first) {
		bytes.append("GIF89a");
		AppendShort(bytes, _size.width());
		AppendShort(bytes, _size.height());
		bytes.append(char(0x70)).append(char(0)).append(char(0));
		bytes.append("\x21\xFF\x0BNETSCAPE2.0\x03\x01", 16);
		AppendShort(bytes, 0);
		bytes.append(char(0));
		_shown = QImage(_size, QImage::Format_RGB32);
	}

	auto cells = std::vector<Cell>(kCellsCount);
	for (auto y = rect.top(); y <= rect.bottom(); ++y) {
		const auto now = reinterpret_cast<const QRgb*>(frame.constScanLine(y));
		const auto was = reinterpret_cast<const QRgb*>(
			_shown.constScanLine(y));
		for (auto x = rect.left(); x <= rect.right(); ++x) {
			if (!skip(x, now[x], was)) {
				const auto color = Dither(now[x], x, y);
				auto &cell = cells[CellIndex(color)];
				++cell.count;
				cell.red += qRed(color);
				cell.green += qGreen(color);
				cell.blue += qBlue(color);
			}
		}
	}
	const auto palette = MakePalette(cells);

	auto pixels = std::vector<uint8>();
	pixels.reserve(size_t(rect.width()) * rect.height());
	for (auto y = rect.top(); y <= rect.bottom(); ++y) {
		const auto now = reinterpret_cast<const QRgb*>(frame.constScanLine(y));
		const auto was = reinterpret_cast<QRgb*>(_shown.scanLine(y));
		for (auto x = rect.left(); x <= rect.right(); ++x) {
			if (skip(x, now[x], was)) {
				pixels.push_back(kTransparent);
			} else {
				const auto index = cells[CellIndex(Dither(now[x], x, y))].color;
				pixels.push_back(index);
				was[x] = palette[index];
			}
		}
	}

	bytes.append("\x21\xF9\x04\x05", 4); // Keep the frame, transparency.
	AppendShort(bytes, std::clamp(delay, 0, 0xFFFF));
	bytes.append(char(kTransparent)).append(char(0));
	bytes.append(char(0x2C));
	AppendShort(bytes, rect.left());
	AppendShort(bytes, rect.top());
	AppendShort(bytes, rect.width());
	AppendShort(bytes, rect.height());
	bytes.append(char(0x87)); // An own palette of 256 colors.
	for (auto i = 0; i != 256; ++i) {
		const auto color = (i < palette.size()) ? palette[i] : qRgb(0, 0, 0);
		bytes.append(char(qRed(color)));
		bytes.append(char(qGreen(color)));
		bytes.append(char(qBlue(color)));
	}
	LzwPacker(bytes).pack(pixels);
	return write(bytes);
}

bool GifWriter::finish() {
	return !_shown.isNull() && write(QByteArray(1, char(0x3B)));
}

bool GifWriter::write(const QByteArray &bytes) {
	return _device->write(bytes) == bytes.size();
}

} // namespace Media
