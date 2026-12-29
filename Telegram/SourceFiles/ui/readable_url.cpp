/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/readable_url.h"

#include "ui/text/text_entity.h"
#include "ui/widgets/fields/input_field.h"

#include <QtCore/QMimeData>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringDecoder>

namespace Ui {
namespace {

// Spaces, punctuation and invisible characters can end a link or make it look
// like another one, so they stay encoded.
[[nodiscard]] QString DecodeLetters(const QString &encoded) {
	const auto bytes = QByteArray::fromPercentEncoding(encoded.toLatin1());
	auto decoder = QStringDecoder(
		QStringDecoder::Utf8,
		QStringDecoder::Flag::Stateless);
	const auto decoded = QString(decoder.decode(bytes));
	if (decoder.hasError()) {
		return encoded;
	}
	auto result = QString();
	auto from = 0;
	for (const auto ch : decoded.toUcs4()) {
		const auto symbol = QString::fromUcs4(
			reinterpret_cast<const char32_t*>(&ch),
			1);
		const auto length = int(symbol.toUtf8().size()) * 3;
		result += QChar::isLetterOrNumber(ch)
			? symbol
			: encoded.mid(from, length);
		from += length;
	}
	return result;
}

} // namespace

QString WithReadableUrls(const QString &text) {
	static const auto kUrl = QRegularExpression(
		u"\\bhttps?://\\S+"_q,
		QRegularExpression::CaseInsensitiveOption);
	static const auto kEncoded = QRegularExpression(
		u"(?:%[89a-f][0-9a-f])+"_q,
		QRegularExpression::CaseInsensitiveOption);

	auto result = QString();
	auto from = 0;
	auto urls = kUrl.globalMatch(text);
	while (urls.hasNext()) {
		const auto url = urls.next();
		auto parts = kEncoded.globalMatch(url.captured());
		while (parts.hasNext()) {
			const auto part = parts.next();
			const auto start = url.capturedStart() + part.capturedStart();
			result += QStringView(text).mid(from, start - from);
			result += DecodeLetters(part.captured());
			from = start + part.capturedLength();
		}
	}
	return result + QStringView(text).mid(from);
}

bool PasteWithReadableUrls(
		not_null<InputField*> field,
		not_null<const QMimeData*> data) {
	if (!data->hasText()
		|| data->hasFormat(TextUtilities::TagsMimeType())) {
		return false;
	}
	const auto text = data->text().replace(u"\r\n"_q, u"\n"_q);
	const auto single = !ranges::any_of(text.trimmed(), [](QChar ch) {
		return ch.isSpace();
	});
	if (data->hasHtml() && !single) {
		return false;
	}
	const auto readable = WithReadableUrls(text);
	if (readable == text) {
		return false;
	}
	field->textCursor().insertText(readable);
	return true;
}

} // namespace Ui
