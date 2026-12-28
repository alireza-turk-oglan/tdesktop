/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/widgets/menu/menu_add_action_callback.h"
#include "ui/widgets/popup_menu.h"

namespace Ui {

struct IosMenuStyle {
	IosMenuStyle();

	style::PopupMenu popup;
	style::Menu attention;
};

class IosPopupMenu final : private IosMenuStyle, public PopupMenu {
public:
	explicit IosPopupMenu(QWidget *parent);

	[[nodiscard]] const style::Menu &attentionStyle() const {
		return attention;
	}

	not_null<PopupMenu*> addIosSubmenu(not_null<Menu::ItemBase*> action);

private:
	std::vector<std::unique_ptr<IosMenuStyle>> _submenuStyles;

};

[[nodiscard]] base::unique_qptr<PopupMenu> CreateIosPopupMenu(
	QWidget *parent,
	const style::PopupMenu &fallback);

[[nodiscard]] bool MenuIconsOnRight(const style::Menu &st);
[[nodiscard]] const style::Menu *IosMenuAttentionStyle(
	not_null<Menu::Menu*> menu);

not_null<Menu::Action*> AddDeleteMenuAction(
	not_null<PopupMenu*> menu,
	const QString &text,
	Fn<void()> callback);
void AddIosMenuGap(not_null<PopupMenu*> menu);

[[nodiscard]] Menu::MenuCallback CreateIosAddActionCallback(
	not_null<PopupMenu*> menu);

} // namespace Ui
