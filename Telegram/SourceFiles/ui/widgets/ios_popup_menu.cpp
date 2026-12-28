/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/widgets/ios_popup_menu.h"

#include "ui/widgets/menu/menu_action.h"
#include "ui/widgets/menu/menu_add_action_callback_factory.h"
#include "ui/ui_utility.h"
#include "styles/style_chat.h"
#include "styles/style_menu_icons.h"

#include <QtGui/QPainter>

namespace Ui {
namespace {

void KeepIconsOnRight(
		not_null<PopupMenu*> menu,
		not_null<IosMenuStyle*> st) {
	menu->menu()->widthValue(
	) | rpl::on_next([=](int width) {
		const auto left = width
			- st::iosMenuIconRight
			- st::menuIconCopy.width();
		st->popup.menu.itemIconPosition.setX(left);
		st->attention.itemIconPosition.setX(left);
		menu->menu()->update();
	}, menu->lifetime());
}

void PaintItemDividers(
		QPainter &p,
		not_null<const Menu::Menu*> menu) {
	const auto left = menu->st().itemPadding.left();
	auto previous = (const Menu::ItemBase*)(nullptr);
	for (const auto &item : menu->items()) {
		if (previous && !previous->isSeparator() && !item->isSeparator()) {
			p.fillRect(
				left,
				item->y(),
				menu->width() - left,
				st::lineWidth,
				st::menuSeparatorFg);
		}
		previous = item.get();
	}
}

void AddItemDividers(not_null<PopupMenu*> menu) {
	const auto inner = menu->menu();
	const auto overlay = CreateChild<RpWidget>(inner.get());
	overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
	overlay->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(overlay);
		PaintItemDividers(p, inner);
	}, overlay->lifetime());
	inner->sizeValue() | rpl::on_next([=](QSize size) {
		overlay->resize(size);
		overlay->raise();
		overlay->update();
	}, overlay->lifetime());
	overlay->show();
}

void ApplyIosLook(not_null<PopupMenu*> menu, not_null<IosMenuStyle*> st) {
	KeepIconsOnRight(menu, st);
	AddItemDividers(menu);
}

} // namespace

IosMenuStyle::IosMenuStyle(const style::PopupMenu &st)
: popup(st)
, attention(st::iosMenuAttention) {
}

IosPopupMenu::IosPopupMenu(QWidget *parent)
: IosMenuStyle(st::iosPopupMenu)
, PopupMenu(parent, IosMenuStyle::popup) {
	ApplyIosLook(this, this);
}

not_null<PopupMenu*> IosPopupMenu::addIosSubmenu(
		not_null<PopupMenu*> parent,
		not_null<Menu::ItemBase*> action,
		const style::PopupMenu &st) {
	submenus.push_back(std::make_unique<IosMenuStyle>(st));
	const auto raw = submenus.back().get();
	const auto result = parent->ensureSubmenu(action, raw->popup);
	ApplyIosLook(result, raw);
	return result;
}

bool MenuIconsOnRight(const style::Menu &st) {
	return st.itemPadding.right() > st.itemPadding.left();
}

const style::Menu *IosMenuAttentionStyle(not_null<Menu::Menu*> menu) {
	const auto ios = dynamic_cast<IosPopupMenu*>(menu->window());
	return ios ? &ios->attentionStyle() : nullptr;
}

not_null<Menu::Action*> AddDeleteMenuAction(
		not_null<PopupMenu*> menu,
		const QString &text,
		Fn<void()> callback) {
	const auto st = IosMenuAttentionStyle(menu->menu());
	if (!st) {
		return menu->addAction(
			text,
			std::move(callback),
			&st::menuIconDelete);
	}
	auto action = base::make_unique_q<Menu::Action>(
		menu->menu(),
		*st,
		text,
		std::move(callback),
		&st::menuIconDeleteAttention,
		&st::menuIconDeleteAttention);
	const auto raw = action.get();
	menu->addAction(std::move(action));
	return raw;
}

void AddIosMenuGap(not_null<PopupMenu*> menu) {
	if (dynamic_cast<IosPopupMenu*>(menu.get())
		&& !menu->empty()
		&& !menu->items().back()->isSeparator()) {
		menu->addSeparator();
	}
}

not_null<PopupMenu*> AddIosSubmenu(
		not_null<PopupMenu*> root,
		not_null<PopupMenu*> parent,
		not_null<Menu::ItemBase*> action) {
	return AddIosSubmenu(root, parent, action, st::iosPopupMenu);
}

not_null<PopupMenu*> AddIosSubmenu(
		not_null<PopupMenu*> root,
		not_null<PopupMenu*> parent,
		not_null<Menu::ItemBase*> action,
		const style::PopupMenu &st) {
	const auto ios = dynamic_cast<IosPopupMenu*>(root.get());
	return ios
		? ios->addIosSubmenu(parent, action, st)
		: parent->ensureSubmenu(action, parent->st());
}

Menu::MenuCallback CreateIosAddActionCallback(not_null<PopupMenu*> menu) {
	auto fallback = Menu::CreateAddActionCallback(menu);
	const auto ios = dynamic_cast<IosPopupMenu*>(menu.get());
	if (!ios) {
		return fallback;
	}
	return Menu::MenuCallback([=](
			Menu::MenuCallback::Args &&args) -> Menu::ItemBase* {
		const auto commonSubmenu = !args.submenuSt
			|| (args.submenuSt == &st::popupMenuWithIcons)
			|| (args.submenuSt == &st::popupMenuExpandedSeparator);
		if (args.fillSubmenu && commonSubmenu) {
			const auto action = menu->addAction(
				args.text,
				std::move(args.handler),
				args.icon);
			args.fillSubmenu(AddIosSubmenu(menu, menu, action));
			return action;
		} else if (args.isAttention && args.icon) {
			return menu->addAction(base::make_unique_q<Menu::Action>(
				menu->menu(),
				ios->attentionStyle(),
				args.text,
				std::move(args.handler),
				args.icon,
				args.icon));
		}
		return fallback(std::move(args));
	});
}

} // namespace Ui
