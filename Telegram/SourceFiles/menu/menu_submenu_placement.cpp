/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "menu/menu_submenu_placement.h"

#include "base/event_filter.h"
#include "base/platform/base_platform_info.h"
#include "ui/widgets/popup_menu.h"

#include <QtGui/QScreen>
#include <QtWidgets/QApplication>

namespace Menu {
namespace {

constexpr auto kPlacedProperty = "_fork_placed_aside";

// Without the shadow.
[[nodiscard]] QRect VisibleRect(not_null<Ui::PopupMenu*> menu) {
	return menu->geometry().marginsRemoved(menu->preparedMargins());
}

[[nodiscard]] Ui::PopupMenu *ParentMenu(not_null<Ui::PopupMenu*> menu) {
	return dynamic_cast<Ui::PopupMenu*>(menu->parentWidget());
}

[[nodiscard]] std::vector<not_null<Ui::PopupMenu*>> Submenus(
		not_null<Ui::PopupMenu*> menu) {
	auto result = std::vector<not_null<Ui::PopupMenu*>>();
	for (const auto child : menu->children()) {
		if (const auto submenu = dynamic_cast<Ui::PopupMenu*>(child)) {
			result.push_back(submenu);
		}
	}
	return result;
}

// The width that the submenu needs together with its own submenus.
[[nodiscard]] int FullWidth(not_null<Ui::PopupMenu*> menu) {
	auto inner = 0;
	for (const auto &submenu : Submenus(menu)) {
		inner = std::max(inner, FullWidth(submenu));
	}
	return menu->menu()->width() + inner;
}

void Place(not_null<Ui::PopupMenu*> submenu) {
	const auto parent = ParentMenu(submenu);
	const auto screen = submenu->screen();
	if (!parent || !screen) {
		return;
	}
	const auto available = screen->availableGeometry();
	const auto now = VisibleRect(submenu);
	const auto origin = VisibleRect(parent);
	const auto width = now.width();
	const auto full = std::max(FullWidth(submenu), width);

	auto shown = std::vector<QRect>();
	for (auto menu = parent; menu; menu = ParentMenu(menu)) {
		shown.push_back(VisibleRect(menu));
	}

	const auto rightRoom = available.x()
		+ available.width()
		- origin.x()
		- origin.width();
	const auto leftRoom = origin.x() - available.x();
	const auto left = [&](bool toRight) {
		return toRight
			? std::min(
				origin.x() + origin.width(),
				available.x() + available.width() - width)
			: std::max(origin.x() - width, available.x());
	};
	const auto covered = [&](bool toRight) {
		const auto rect = QRect(QPoint(left(toRight), now.y()), now.size());
		auto result = int64();
		for (const auto &other : shown) {
			const auto both = rect.intersected(other);
			result += int64(both.width()) * both.height();
		}
		return result;
	};
	const auto right = covered(true);
	const auto other = covered(false);
	const auto toRight = (right != other)
		? (right < other)
		: (rightRoom >= full || rightRoom >= leftRoom);
	submenu->move(submenu->x() + left(toRight) - now.x(), submenu->y());
}

void Watch(not_null<Ui::PopupMenu*> menu) {
	if (menu->property(kPlacedProperty).toBool()) {
		return;
	}
	menu->setProperty(kPlacedProperty, true);
	base::install_event_filter(menu, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Show && !e->spontaneous()) {
			Place(menu);

			// The submenus can be added after this menu was created.
			for (const auto &submenu : Submenus(menu)) {
				Watch(submenu);
			}
		}
		return base::EventFilterResult::Continue;
	});
}

} // namespace

void KeepSubmenusAside(not_null<Ui::PopupMenu*> menu) {
	// The compositor places the menus there.
	if (Platform::IsWayland()) {
		return;
	}
	auto root = menu;
	while (const auto parent = ParentMenu(root)) {
		root = parent;
	}
	Watch(root);
}

} // namespace Menu
