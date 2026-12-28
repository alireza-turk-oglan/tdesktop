/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "data/data_msg_id.h"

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

// Downloads a few files at a time, without a box.
void AddToQueue(
	not_null<Window::SessionController*> controller,
	const MessageIdsList &ids);

struct QueuedFile {
	GlobalMsgId id;
	QString path;
	int64 ready = 0;
	int64 size = 0;
};

// All the files that are not downloaded yet, also from Start().
[[nodiscard]] std::vector<QueuedFile> QueuedFiles();
[[nodiscard]] rpl::producer<> QueueChanges();
[[nodiscard]] rpl::producer<> QueueProgress();
bool CancelQueued(GlobalMsgId id);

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
