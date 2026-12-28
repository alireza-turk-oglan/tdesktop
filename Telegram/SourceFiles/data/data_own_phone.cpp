/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "data/data_own_phone.h"

#include "core/application.h"
#include "data/data_user.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "ui/fork_options.h"
#include "ui/text/text_utilities.h"

namespace Fork {
namespace {

[[nodiscard]] QString OnlyDigits(const QString &phone) {
	auto result = QString();
	result.reserve(phone.size());
	for (const auto ch : phone) {
		if (ch.isDigit()) {
			result.append(ch);
		}
	}
	return result;
}

} // namespace

bool HidePhone(const QString &phone) {
	if (!Enabled(Option::HidePhones)) {
		return false;
	}
	const auto digits = OnlyDigits(phone);
	if (digits.isEmpty()) {
		return false;
	}
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (account->sessionExists()
			&& OnlyDigits(account->session().user()->phone()) == digits) {
			return true;
		}
	}
	return false;
}

TextWithEntities PhoneWithSpoiler(const QString &phone) {
	return HidePhone(phone)
		? Ui::Text::Wrapped({ phone }, EntityType::Spoiler)
		: TextWithEntities{ phone };
}

QString PhoneWithoutDigits(QString phone) {
	if (HidePhone(phone)) {
		for (auto &ch : phone) {
			if (ch.isDigit()) {
				ch = QChar(0x2022);
			}
		}
	}
	return phone;
}

} // namespace Fork
