/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "mtproto/details/mtproto_dump_to_json.h"

namespace MTP::details {
namespace {

constexpr auto kMaxDepth = 128;

class Converter final {
public:
	explicit Converter(QStringView text) : _text(text) {
	}

	[[nodiscard]] QString convert() {
		return (value(0) && (skipSpaces(), _position == _text.size()))
			? _result
			: QString();
	}

private:
	[[nodiscard]] bool value(int depth);
	[[nodiscard]] bool object(int depth);
	[[nodiscard]] bool vector(int depth);
	[[nodiscard]] bool string();
	[[nodiscard]] bool plain();

	void skipSpaces() {
		while (_position < _text.size() && _text[_position].isSpace()) {
			++_position;
		}
	}
	[[nodiscard]] bool skip(QStringView part) {
		if (!_text.mid(_position).startsWith(part)) {
			return false;
		}
		_position += part.size();
		return true;
	}
	[[nodiscard]] QStringView readTill(QStringView part) {
		const auto till = _text.indexOf(part, _position);
		if (till < 0) {
			return {};
		}
		const auto result = _text.mid(_position, till - _position);
		_position = till + part.size();
		return result;
	}
	[[nodiscard]] QStringView readName() {
		const auto from = _position;
		while (_position < _text.size()
			&& (_text[_position].isLetterOrNumber()
				|| _text[_position] == '_'
				|| _text[_position] == '.')) {
			++_position;
		}
		return _text.mid(from, _position - from);
	}
	void newLine(int depth) {
		_result += '\n' + QString(depth * 2, ' ');
	}

	const QStringView _text;
	qsizetype _position = 0;
	QString _result;

};

bool Converter::value(int depth) {
	skipSpaces();
	if (depth > kMaxDepth || _position == _text.size()) {
		return false;
	}
	const auto ch = _text[_position];
	return (ch == '{')
		? object(depth)
		: (ch == '[')
		? vector(depth)
		: (ch == '"')
		? string()
		: plain();
}

bool Converter::object(int depth) {
	++_position;
	skipSpaces();
	const auto name = readName();
	if (name.isEmpty()) {
		return false;
	}
	skipSpaces();
	if ((name == u"boolTrue") || (name == u"boolFalse")) {
		_result += (name == u"boolTrue") ? u"true"_q : u"false"_q;
		return skip(u"}");
	}
	_result += u"{"_q;
	newLine(depth + 1);
	_result += u"\"_\": \""_q + name.toString() + '"';
	while (!skip(u"}")) {
		const auto field = readName();
		if (field.isEmpty() || !skip(u":")) {
			return false;
		}
		const auto size = _result.size();
		_result += ',';
		newLine(depth + 1);
		_result += '"' + field.toString() + u"\": "_q;
		if (!value(depth + 1)) {
			return false;
		} else if (field == u"flags" || field == u"flags2") {
			_result.resize(size);
		}
		skipSpaces();
		if (skip(u",")) {
			skipSpaces();
		}
	}
	newLine(depth);
	_result += '}';
	return true;
}

bool Converter::vector(int depth) {
	if (!skip(u"[ vector<") || readTill(u")").isEmpty()) {
		return false;
	}
	_result += '[';
	skipSpaces();
	auto empty = true;
	while (!skip(u"]")) {
		if (!empty) {
			_result += ',';
		}
		empty = false;
		newLine(depth + 1);
		if (!value(depth + 1)) {
			return false;
		}
		skipSpaces();
		if (skip(u",")) {
			skipSpaces();
		}
	}
	if (!empty) {
		newLine(depth);
	}
	_result += ']';
	return true;
}

// The dump escapes only the backslash, the quote and the line break.
bool Converter::string() {
	_result += '"';
	++_position;
	while (_position < _text.size()) {
		const auto ch = _text[_position++];
		if (ch == '"') {
			_result += '"';
			return skip(u" [STRING]");
		} else if (ch == '\\') {
			if (_position == _text.size()) {
				return false;
			}
			_result += ch;
			_result += _text[_position++];
		} else if (ch.unicode() < 0x20) {
			_result += u"\\u%1"_q.arg(int(ch.unicode()), 4, 16, QChar('0'));
		} else {
			_result += ch;
		}
	}
	return false;
}

bool Converter::plain() {
	if (skip(u"YES [")) {
		_result += u"true"_q;
		return !readTill(u"]").isEmpty();
	}
	const auto data = readTill(u" [");
	const auto type = readTill(u"]");
	if (data.isEmpty() || type.isEmpty()) {
		return false;
	} else if (type == u"LONG") {
		// The dump shows it as unsigned.
		_result += QString::number(qint64(data.toULongLong()));
	} else if (type == u"INT" || type == u"DOUBLE") {
		_result += data;
	} else {
		// Bytes in hex or a number that is longer than JSON readers accept.
		_result += '"' + data.toString() + '"';
	}
	return true;
}

} // namespace

QString DumpTextToJson(const QString &dump) {
	return Converter(dump).convert();
}

} // namespace MTP::details
