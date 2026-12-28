/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace TurkDownloader {

[[nodiscard]] bool CanDownload(not_null<const HistoryItem*> item);

void Start(
	not_null<Window::SessionController*> controller,
	const MessageIdsList &ids);

[[nodiscard]] Fn<void()> StartCallback(
	not_null<Window::SessionController*> controller,
	MessageIdsList ids,
	Fn<void()> started = nullptr);

void AddMenuAction(
	not_null<Ui::PopupMenu*> menu,
	not_null<Window::SessionController*> controller,
	MessageIdsList ids,
	Fn<void()> started = nullptr);

} // namespace TurkDownloader
