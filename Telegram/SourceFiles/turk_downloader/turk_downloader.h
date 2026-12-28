/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "data/data_msg_id.h"

namespace Main {
class Session;
} // namespace Main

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

// The files wait in the queue until StartQueued() is called for them.
// The queue is saved, its files wait again after a restart.
void AddToQueue(
	not_null<Window::SessionController*> controller,
	const MessageIdsList &ids);

void RestoreQueue(not_null<Main::Session*> session);

struct QueuedFile {
	GlobalMsgId id;
	QString path;
	int64 ready = 0;
	int64 size = 0;
	bool paused = false;
};

// All the files that are not downloaded yet, also from Start().
[[nodiscard]] std::vector<QueuedFile> QueuedFiles();
[[nodiscard]] rpl::producer<> QueueChanges();
[[nodiscard]] rpl::producer<> QueueProgress();
void StartQueued(const base::flat_set<GlobalMsgId> &ids);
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
