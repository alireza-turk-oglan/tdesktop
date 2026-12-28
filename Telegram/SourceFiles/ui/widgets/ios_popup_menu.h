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
	explicit IosMenuStyle(const style::PopupMenu &st);

	style::PopupMenu popup;
	style::Menu attention;

	// In a base class, so that they outlive the submenus.
	std::vector<std::unique_ptr<IosMenuStyle>> submenus;
};

class IosPopupMenu final : private IosMenuStyle, public PopupMenu {
public:
	explicit IosPopupMenu(QWidget *parent);

	[[nodiscard]] const style::Menu &attentionStyle() const {
		return attention;
	}

	// The parent is this menu or any submenu inside it.
	not_null<PopupMenu*> addIosSubmenu(
		not_null<PopupMenu*> parent,
		not_null<Menu::ItemBase*> action,
		const style::PopupMenu &st);

};

[[nodiscard]] bool MenuIconsOnRight(const style::Menu &st);
[[nodiscard]] const style::Menu *IosMenuAttentionStyle(
	not_null<Menu::Menu*> menu);

not_null<Menu::Action*> AddDeleteMenuAction(
	not_null<PopupMenu*> menu,
	const QString &text,
	Fn<void()> callback);
void AddIosMenuGap(not_null<PopupMenu*> menu);

// The parent is the root menu or any submenu inside it. If the root is
// not an iOS style one, the submenu looks like the parent.
not_null<PopupMenu*> AddIosSubmenu(
	not_null<PopupMenu*> root,
	not_null<PopupMenu*> parent,
	not_null<Menu::ItemBase*> action);
not_null<PopupMenu*> AddIosSubmenu(
	not_null<PopupMenu*> root,
	not_null<PopupMenu*> parent,
	not_null<Menu::ItemBase*> action,
	const style::PopupMenu &st);

[[nodiscard]] Menu::MenuCallback CreateIosAddActionCallback(
	not_null<PopupMenu*> menu);

} // namespace Ui
