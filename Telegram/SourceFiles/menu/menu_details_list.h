/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "lang/lang_keys.h"

class PeerData;

namespace Data {
struct ApiField;
} // namespace Data

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Menu {

struct Detail {
	QString label;
	QString value;
	QString readable; // Shown instead of the value, if any.
};

class Details final {
public:
	// Empty values are skipped.
	void add(const tr::phrase<> &label, const QString &value);
	void add(std::vector<Data::ApiField> &&fields);
	void addYes(const tr::phrase<> &label, bool value); // Skips false.
	void addCount(const tr::phrase<> &label, int count);
	void addPeer(
		const tr::phrase<> &label,
		const tr::phrase<> &idLabel,
		not_null<PeerData*> peer);

	[[nodiscard]] const std::vector<Detail> &list() const {
		return _list;
	}

private:
	std::vector<Detail> _list;

};

[[nodiscard]] QString FormatDetailsDate(TimeId date);
[[nodiscard]] QString FormatDetailsUsername(not_null<PeerData*> peer);
[[nodiscard]] QString FormatDetailsUsernames(
	not_null<PeerData*> peer,
	const std::vector<QString> &usernames);
[[nodiscard]] QString FormatDetailsYesNo(bool value);
[[nodiscard]] QString FormatDetailsPhotoDc(not_null<PeerData*> peer);

// A click on any of the details copies it.
void FillDetailsSubmenu(
	not_null<Ui::PopupMenu*> menu,
	const Details &details,
	not_null<Window::SessionController*> controller);

// Collects the details again when the full information is received.
void FillDetailsSubmenu(
	not_null<Ui::PopupMenu*> menu,
	not_null<PeerData*> peer,
	Fn<Details()> collect,
	not_null<Window::SessionController*> controller);

} // namespace Menu
