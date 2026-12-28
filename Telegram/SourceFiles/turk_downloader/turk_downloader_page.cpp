/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "turk_downloader/turk_downloader_page.h"

#include "base/timer.h"
#include "base/unique_qptr.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/file_utilities.h"
#include "data/data_channel.h"
#include "data/data_document.h"
#include "data/data_document_resolver.h"
#include "data/data_download_manager.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_helpers.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "menu/menu_checked_action.h"
#include "turk_downloader/turk_downloader.h"
#include "ui/boxes/confirm_box.h"
#include "ui/image/image.h"
#include "ui/text/format_values.h"
#include "ui/toast/toast.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/discrete_sliders.h"
#include "ui/widgets/popup_menu.h"
#include "ui/painter.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_turk_downloader.h"
#include "styles/style_widgets.h"

namespace TurkDownloader {
namespace {

constexpr auto kRefreshDelay = crl::time(200);
constexpr auto kMaxChatsInMenu = 50;

enum class Tab {
	All,
	Downloaded,
	Queue,
};

enum class MediaKind {
	Photo,
	Video,
	Music,
	Voice,
	File,
};

enum class ChatKind {
	User,
	Group,
	Channel,
	Bot,
};

struct ChatKey {
	uint64 sessionUniqueId = 0;
	PeerId peerId = 0;

	friend inline constexpr auto operator<=>(ChatKey, ChatKey) = default;
	friend inline constexpr bool operator==(ChatKey, ChatKey) = default;
};

enum class RowAction {
	None,
	Main,
	ShowInChat,
};

struct Row {
	GlobalMsgId id;
	ChatKey chat;
	QString chatName;
	ChatKind chatKind = ChatKind::User;
	MediaKind kind = MediaKind::File;
	QString name;
	QString path;
	Data::DownloadDate started = 0;
	int64 ready = 0;
	int64 size = 0;
	bool loading = false;
	bool paused = false;
	bool inChat = false;
};

struct Filter {
	Tab tab = Tab::All;
	std::optional<MediaKind> kind;
	std::optional<ChatKind> chatKind;
	std::optional<ChatKey> chat;
};

[[nodiscard]] MediaKind ComputeMediaKind(const Data::DownloadObject &object) {
	const auto document = object.document;
	if (!document) {
		return MediaKind::Photo;
	}
	// Files without a message have only the mime type.
	const auto mime = document->mimeString();
	return (document->isVoiceMessage() || document->isVideoMessage())
		? MediaKind::Voice
		: (document->isVideoFile()
			|| document->isAnimation()
			|| mime.startsWith(u"video/"_q))
		? MediaKind::Video
		: (document->isAudioFile() || mime.startsWith(u"audio/"_q))
		? MediaKind::Music
		: (document->isImage() || mime.startsWith(u"image/"_q))
		? MediaKind::Photo
		: MediaKind::File;
}

[[nodiscard]] ChatKind ComputeChatKind(PeerId peerId, PeerData *peer) {
	if (const auto user = peer ? peer->asUser() : nullptr) {
		return user->isBot() ? ChatKind::Bot : ChatKind::User;
	}
	return peerIsUser(peerId)
		? ChatKind::User
		: (peerIsChannel(peerId) && (!peer || peer->isBroadcast()))
		? ChatKind::Channel
		: ChatKind::Group;
}

[[nodiscard]] Row PrepareRow(
		const Data::DownloadObject &object,
		PeerId peerId,
		const QString &path) {
	const auto session = &object.item->history()->session();
	const auto peer = session->data().peerLoaded(peerId);
	return {
		.id = object.item->globalId(),
		.chat = { session->uniqueId(), peerId },
		.chatName = (!peer
			? QString()
			: peer->isSelf()
			? tr::lng_saved_messages(tr::now)
			: peer->name()),
		.chatKind = ComputeChatKind(peerId, peer),
		.kind = ComputeMediaKind(object),
		.name = QFileInfo(path).fileName(),
		.path = path,
		.inChat = object.item->isHistoryEntry(),
	};
}

// The queue goes first, then the files starting with the latest one.
[[nodiscard]] std::vector<Row> CollectRows() {
	auto &manager = Core::App().downloadManager();
	auto result = std::vector<Row>();
	auto queuedIds = base::flat_set<GlobalMsgId>();
	auto order = Data::DownloadDate();
	for (const auto &file : QueuedFiles()) {
		const auto item = MessageByGlobalId(file.id);
		const auto media = item ? item->media() : nullptr;
		if (!media || !queuedIds.emplace(file.id).second) {
			continue;
		}
		auto row = PrepareRow({
			.item = item,
			.document = media->document(),
			.photo = media->photo(),
		}, item->history()->peer->id, file.path);
		row.started = ++order;
		row.ready = file.ready;
		row.size = file.size;
		row.loading = true;
		row.paused = file.paused;
		result.push_back(std::move(row));
	}
	for (const auto id : manager.loadingList()) {
		if (!id->done
			&& !queuedIds.contains(id->object.item->globalId())) {
			auto row = PrepareRow(
				id->object,
				id->object.item->history()->peer->id,
				id->path);
			row.started = id->started;
			row.ready = id->ready;
			row.size = id->total;
			row.loading = true;
			result.push_back(std::move(row));
		}
	}
	const auto queued = int(result.size());
	for (const auto id : manager.loadedList()) {
		if (!id->path.isEmpty()) {
			auto row = PrepareRow(*id->object, id->itemId.peer, id->path);
			row.started = id->started;
			row.size = id->size;
			result.push_back(std::move(row));
		}
	}
	const auto files = begin(result) + queued;
	ranges::sort(begin(result), files, ranges::less(), &Row::started);
	ranges::sort(files, end(result), ranges::greater(), &Row::started);
	return result;
}

[[nodiscard]] bool Matches(const Filter &filter, const Row &row) {
	return (filter.tab == Tab::All
		|| row.loading == (filter.tab == Tab::Queue))
		&& (!filter.kind || row.kind == *filter.kind)
		&& (!filter.chatKind || row.chatKind == *filter.chatKind)
		&& (!filter.chat || row.chat == *filter.chat);
}

[[nodiscard]] QString KindText(MediaKind kind) {
	switch (kind) {
	case MediaKind::Photo: return tr::lng_media_type_photos(tr::now);
	case MediaKind::Video: return tr::lng_media_type_videos(tr::now);
	case MediaKind::Music: return tr::lng_media_type_songs(tr::now);
	case MediaKind::Voice: return tr::lng_media_type_audios(tr::now);
	case MediaKind::File: return tr::lng_media_type_files(tr::now);
	}
	Unexpected("Kind in KindText.");
}

[[nodiscard]] const style::icon &KindIcon(MediaKind kind) {
	switch (kind) {
	case MediaKind::Photo: return st::menuIconPhoto;
	case MediaKind::Video: return st::menuIconVideoChat;
	case MediaKind::Music: return st::menuIconSoundOn;
	case MediaKind::Voice: return st::menuIconChatBubble;
	case MediaKind::File: return st::menuIconFile;
	}
	Unexpected("Kind in KindIcon.");
}

[[nodiscard]] QString ChatKindText(ChatKind kind) {
	switch (kind) {
	case ChatKind::User: return tr::lng_turk_downloader_users(tr::now);
	case ChatKind::Group: return tr::lng_turk_downloader_groups(tr::now);
	case ChatKind::Channel: return tr::lng_turk_downloader_channels(tr::now);
	case ChatKind::Bot: return tr::lng_turk_downloader_bots(tr::now);
	}
	Unexpected("Kind in ChatKindText.");
}

[[nodiscard]] const style::icon &ChatKindIcon(ChatKind kind) {
	switch (kind) {
	case ChatKind::User: return st::menuIconProfile;
	case ChatKind::Group: return st::menuIconGroups;
	case ChatKind::Channel: return st::menuIconChannel;
	case ChatKind::Bot: return st::menuIconBot;
	}
	Unexpected("Kind in ChatKindIcon.");
}

[[nodiscard]] QString RowStatus(const Row &row) {
	auto parts = QStringList();
	if (row.paused) {
		parts.push_back(tr::lng_turk_downloader_not_started(tr::now));
	}
	parts.push_back((row.loading && !row.paused)
		? Ui::FormatDownloadText(row.ready, row.size)
		: Ui::FormatSizeText(row.size));
	if (!row.loading) {
		parts.push_back(langDateTime(base::unixtime::parse(
			Data::DateFromDownloadDate(row.started))));
	}
	if (!row.chatName.isEmpty()) {
		parts.push_back(row.chatName);
	}
	return parts.join(u" \u2022 "_q);
}

void CancelLoading(const std::vector<GlobalMsgId> &ids) {
	auto &manager = Core::App().downloadManager();
	for (const auto &id : ids) {
		if (CancelQueued(id)) {
			continue;
		}
		const auto item = MessageByGlobalId(id);
		if (!item) {
			continue;
		} else if (manager.loadingExternalState(item)) {
			manager.cancelLoadingExternal(item);
		} else if (const auto media = item->media()) {
			if (const auto document = media->document()) {
				document->cancel();
			}
		}
	}
}

class List final : public Ui::RpWidget {
public:
	List(QWidget *parent, not_null<Window::SessionController*> controller);

	void setFilter(const Filter &filter);

	[[nodiscard]] const std::vector<Row> &rows() const {
		return _rows;
	}
	[[nodiscard]] bool hasShown(bool loading) const;
	[[nodiscard]] bool hasShownPaused() const;
	void startShown();
	void cancelShown();
	void deleteShown();

	[[nodiscard]] rpl::producer<> refreshed() const {
		return _refreshed.events();
	}
	[[nodiscard]] rpl::producer<> closeRequests() const {
		return _closeRequests.events();
	}

private:
	int resizeGetHeight(int newWidth) override;
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;
	void leaveEventHook(QEvent *e) override;

	void refresh();
	void refreshShown();
	void refreshProgress();
	void paintRow(QPainter &p, const Row &row, int top, bool over);
	void updateOver(QPoint position);
	void paintThumbnail(QPainter &p, const Row &row, QRect rect, bool over);
	void setOver(int index, RowAction action);
	[[nodiscard]] QRect actionRect(int index) const;
	[[nodiscard]] QRect showInChatRect(int index) const;

	void open(const Row &row);
	void showInFolder(const Row &row);
	void showInChat(const Row &row);
	void confirmDelete(const std::vector<GlobalMsgId> &ids);
	[[nodiscard]] bool checkExists(const Row &row);

	const not_null<Window::SessionController*> _controller;
	Filter _filter;
	std::vector<Row> _rows;
	std::vector<int> _shown;
	int _over = -1;
	int _pressed = -1;
	RowAction _overAction = RowAction::None;
	RowAction _pressedAction = RowAction::None;
	base::flat_set<uint64> _thumbnailSessions;
	base::Timer _refreshTimer;
	base::unique_qptr<Ui::PopupMenu> _menu;
	rpl::event_stream<> _refreshed;
	rpl::event_stream<> _closeRequests;

};

List::List(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: RpWidget(parent)
, _controller(controller)
, _refreshTimer([=] { refresh(); }) {
	setMouseTracking(true);

	auto &manager = Core::App().downloadManager();
	rpl::merge(
		QueueChanges(),
		manager.loadingListChanges(),
		manager.loadedAdded() | rpl::to_empty,
		manager.loadedRemoved() | rpl::to_empty,
		manager.loadedResolveDone()
	) | rpl::on_next([=] {
		if (!_refreshTimer.isActive()) {
			_refreshTimer.callOnce(kRefreshDelay);
		}
	}, lifetime());

	rpl::merge(
		QueueProgress(),
		manager.loadingProgressValue() | rpl::to_empty
	) | rpl::on_next([=] {
		refreshProgress();
	}, lifetime());

	refresh();
}

void List::setFilter(const Filter &filter) {
	_filter = filter;
	refreshShown();
}

void List::refresh() {
	_rows = CollectRows();
	for (const auto &row : _rows) {
		if (_thumbnailSessions.contains(row.id.sessionUniqueId)) {
			continue;
		} else if (const auto item = MessageByGlobalId(row.id)) {
			_thumbnailSessions.emplace(row.id.sessionUniqueId);
			item->history()->session().downloaderTaskFinished(
			) | rpl::on_next([=] {
				update();
			}, lifetime());
		}
	}
	refreshShown();
}

void List::refreshShown() {
	_shown.clear();
	for (auto i = 0, count = int(_rows.size()); i != count; ++i) {
		if (Matches(_filter, _rows[i])) {
			_shown.push_back(i);
		}
	}
	_pressed = -1;
	setOver(-1, RowAction::None);
	resizeToWidth(width());
	if (underMouse()) {
		updateOver(mapFromGlobal(QCursor::pos()));
	}
	update();
	_refreshed.fire({});
}

void List::refreshProgress() {
	auto progress = base::flat_map<GlobalMsgId, std::pair<int64, int64>>();
	for (const auto &file : QueuedFiles()) {
		progress.emplace(file.id, std::pair(file.ready, file.size));
	}
	for (const auto id : Core::App().downloadManager().loadingList()) {
		progress.emplace(
			id->object.item->globalId(),
			std::pair(id->ready, id->total));
	}
	for (auto &row : _rows) {
		if (!row.loading) {
			break;
		} else if (const auto i = progress.find(row.id); i != end(progress)) {
			row.ready = i->second.first;
			row.size = i->second.second;
		}
	}
	update();
}

bool List::hasShown(bool loading) const {
	return ranges::any_of(_shown, [&](int index) {
		return _rows[index].loading == loading;
	});
}

bool List::hasShownPaused() const {
	return ranges::any_of(_shown, [&](int index) {
		return _rows[index].paused;
	});
}

void List::startShown() {
	auto ids = base::flat_set<GlobalMsgId>();
	for (const auto index : _shown) {
		if (_rows[index].paused) {
			ids.emplace(_rows[index].id);
		}
	}
	StartQueued(ids);
}

void List::cancelShown() {
	auto ids = std::vector<GlobalMsgId>();
	for (const auto index : _shown) {
		if (_rows[index].loading) {
			ids.push_back(_rows[index].id);
		}
	}
	CancelLoading(ids);
}

void List::deleteShown() {
	auto ids = std::vector<GlobalMsgId>();
	for (const auto index : _shown) {
		if (!_rows[index].loading) {
			ids.push_back(_rows[index].id);
		}
	}
	confirmDelete(ids);
}

int List::resizeGetHeight(int newWidth) {
	return std::max(
		int(_shown.size()) * st::turkDownloaderPageRow,
		st::turkDownloaderPageEmpty);
}

QRect List::actionRect(int index) const {
	const auto size = st::turkDownloaderPageRow;
	return QRect(width() - size, index * size, size, size);
}

QRect List::showInChatRect(int index) const {
	const auto action = actionRect(index);
	const auto width = st::turkDownloaderPageAction;
	return QRect(action.x() - width, action.y(), width, action.height());
}

void List::paintThumbnail(
		QPainter &p,
		const Row &row,
		QRect rect,
		bool over) {
	const auto item = MessageByGlobalId(row.id);
	const auto media = item ? item->media() : nullptr;
	const auto photo = media ? media->photo() : nullptr;
	const auto document = media ? media->document() : nullptr;
	const auto image = photo
		? photo->getReplyPreview(item)
		: document
		? document->getReplyPreview(item)
		: nullptr;
	if (image) {
		p.drawPixmap(rect.topLeft(), image->pixSingle(rect.size(), {
			.options = Images::Option::RoundSmall,
			.outer = rect.size(),
		}));
		return;
	}
	{
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(over ? st::windowBgRipple : st::windowBgOver);
		p.drawEllipse(rect);
	}
	KindIcon(row.kind).paintInCenter(p, rect);
}

void List::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	const auto clip = e->rect();
	const auto count = int(_shown.size());
	if (!count) {
		p.setFont(st::normalFont);
		p.setPen(st::windowSubTextFg);
		p.drawText(
			rect(),
			style::al_center,
			(_filter.tab == Tab::Queue
				? tr::lng_turk_downloader_empty_queue
				: tr::lng_turk_downloader_empty)(tr::now));
		return;
	}
	const auto height = st::turkDownloaderPageRow;
	const auto from = std::clamp(clip.top() / height, 0, count);
	const auto till = std::clamp(clip.bottom() / height + 1, 0, count);
	for (auto i = from; i != till; ++i) {
		paintRow(p, _rows[_shown[i]], i * height, i == _over);
	}
}

void List::paintRow(QPainter &p, const Row &row, int top, bool over) {
	const auto height = st::turkDownloaderPageRow;
	const auto &padding = st::boxRowPadding;
	if (over) {
		p.fillRect(0, top, width(), height, st::windowBgOver);
	}

	const auto size = st::turkDownloaderPageIcon;
	const auto thumbnail = QRect(
		padding.left(),
		top + (height - size) / 2,
		size,
		size);
	paintThumbnail(p, row, thumbnail, over);

	const auto left = thumbnail.x() + size + st::turkDownloaderSkip;
	const auto available = width()
		- height
		- (row.inChat ? st::turkDownloaderPageAction : 0)
		- left;
	const auto &nameFont = st::semiboldFont;
	const auto &statusFont = st::normalFont;
	const auto textTop = top
		+ (height - nameFont->height - statusFont->height) / 2;
	p.setFont(nameFont);
	p.setPen(st::windowFg);
	p.drawText(
		left,
		textTop + nameFont->ascent,
		nameFont->elided(row.name, available, Qt::ElideMiddle));
	p.setFont(statusFont);
	p.setPen(st::windowSubTextFg);
	p.drawText(
		left,
		textTop + nameFont->height + statusFont->ascent,
		statusFont->elided(RowStatus(row), available));

	if (row.loading && row.size > 0) {
		const auto line = st::turkDownloaderPageLine;
		const auto progress = std::clamp(
			row.ready / float64(row.size),
			0.,
			1.);
		p.fillRect(
			left,
			top + height - line,
			int(base::SafeRound(available * progress)),
			line,
			st::windowBgActive);
	}

	const auto &icon = row.loading
		? st::menuIconCancel
		: st::menuIconShowInFolder;
	const auto index = top / height;
	icon.paintInCenter(p, actionRect(index));
	if (row.inChat) {
		st::menuIconShowInChat.paintInCenter(p, showInChatRect(index));
	}
}

void List::setOver(int index, RowAction action) {
	if (_over != index) {
		_over = index;
		update();
	}
	_overAction = action;
	setCursor(index >= 0 ? style::cur_pointer : style::cur_default);
}

void List::updateOver(QPoint position) {
	const auto index = rect().contains(position)
		? (position.y() / st::turkDownloaderPageRow)
		: -1;
	if (index < 0 || index >= int(_shown.size())) {
		setOver(-1, RowAction::None);
	} else {
		setOver(index, actionRect(index).contains(position)
			? RowAction::Main
			: (_rows[_shown[index]].inChat
				&& showInChatRect(index).contains(position))
			? RowAction::ShowInChat
			: RowAction::None);
	}
}

void List::mouseMoveEvent(QMouseEvent *e) {
	updateOver(e->pos());
}

void List::leaveEventHook(QEvent *e) {
	setOver(-1, RowAction::None);
}

void List::mousePressEvent(QMouseEvent *e) {
	updateOver(e->pos());
	if (e->button() == Qt::LeftButton) {
		_pressed = _over;
		_pressedAction = _overAction;
	}
}

void List::mouseReleaseEvent(QMouseEvent *e) {
	updateOver(e->pos());
	const auto pressed = std::exchange(_pressed, -1);
	if (e->button() != Qt::LeftButton
		|| pressed < 0
		|| pressed != _over
		|| _pressedAction != _overAction) {
		return;
	}
	const auto row = _rows[_shown[pressed]];
	if (_overAction == RowAction::ShowInChat) {
		showInChat(row);
	} else if (_overAction == RowAction::None) {
		if (row.loading) {
			showInChat(row);
		} else {
			open(row);
		}
	} else if (row.loading) {
		CancelLoading({ row.id });
	} else {
		showInFolder(row);
	}
}

void List::contextMenuEvent(QContextMenuEvent *e) {
	updateOver(mapFromGlobal(e->globalPos()));
	if (_over < 0) {
		return;
	}
	const auto row = _rows[_shown[_over]];
	_menu = base::make_unique_q<Ui::PopupMenu>(
		this,
		st::popupMenuWithIcons);
	if (!row.loading) {
		_menu->addAction(tr::lng_open_link(tr::now), [=] {
			open(row);
		}, &st::menuIconFile);
		_menu->addAction(tr::lng_context_show_in_folder(tr::now), [=] {
			showInFolder(row);
		}, &st::menuIconShowInFolder);
	}
	const auto item = MessageByGlobalId(row.id);
	if (item && item->isHistoryEntry()) {
		_menu->addAction(tr::lng_context_to_msg(tr::now), [=] {
			showInChat(row);
		}, &st::menuIconShowInChat);
	}
	if (row.paused) {
		_menu->addAction(tr::lng_turk_downloader_start(tr::now), [=] {
			StartQueued({ row.id });
		}, &st::menuIconDownload);
	}
	if (row.loading) {
		_menu->addAction(tr::lng_context_cancel_download(tr::now), [=] {
			CancelLoading({ row.id });
		}, &st::menuIconCancel);
	} else {
		_menu->addAction(tr::lng_context_delete_from_disk(tr::now), [=] {
			confirmDelete({ row.id });
		}, &st::menuIconDelete);
	}
	_menu->popup(e->globalPos());
}

bool List::checkExists(const Row &row) {
	if (QFileInfo::exists(row.path)) {
		return true;
	}
	_controller->showToast(tr::lng_turk_downloader_missing(tr::now));
	return false;
}

void List::open(const Row &row) {
	if (checkExists(row)) {
		Data::LaunchWithWarning(
			_controller->uiShow(),
			row.path,
			MessageByGlobalId(row.id));
	}
}

void List::showInFolder(const Row &row) {
	if (checkExists(row)) {
		File::ShowInFolder(row.path);
	}
}

void List::showInChat(const Row &row) {
	const auto item = MessageByGlobalId(row.id);
	if (item && item->isHistoryEntry()) {
		const auto handler = JumpToMessageClickHandler(item);
		_closeRequests.fire({});
		handler->onClick({});
	}
}

// All the files of a message are deleted together.
void List::confirmDelete(const std::vector<GlobalMsgId> &ids) {
	const auto unique = base::flat_set<GlobalMsgId>(begin(ids), end(ids));
	const auto count = int(ranges::count_if(_rows, [&](const Row &row) {
		return !row.loading && unique.contains(row.id);
	}));
	if (!count) {
		return;
	}
	const auto inCloud = ranges::all_of(unique, [](const GlobalMsgId &id) {
		const auto item = MessageByGlobalId(id);
		return item && item->isHistoryEntry();
	});
	auto text = tr::lng_downloads_delete_sure(tr::now, lt_count, count);
	if (inCloud) {
		text += u"\n\n"_q + tr::lng_downloads_delete_in_cloud(tr::now);
	}
	_controller->show(Ui::MakeConfirmBox({
		.text = text,
		.confirmed = [=](Fn<void()> close) {
			Core::App().downloadManager().deleteFiles(
				std::vector<GlobalMsgId>(begin(unique), end(unique)));
			close();
		},
		.confirmText = tr::lng_box_delete(),
		.confirmStyle = &st::attentionBoxButton,
	}));
}

struct State {
	Filter filter;
	List *list = nullptr;
	Ui::LinkButton *kind = nullptr;
	Ui::LinkButton *chat = nullptr;
	base::unique_qptr<Ui::PopupMenu> menu;
	std::optional<std::tuple<bool, bool, bool>> buttons;
};

void ShowMenu(not_null<State*> state, not_null<Ui::LinkButton*> button) {
	state->menu->popup(button->mapToGlobal(QPoint(0, button->height())));
}

[[nodiscard]] QString ChatFilterText(not_null<const State*> state) {
	const auto &filter = state->filter;
	if (filter.chatKind) {
		return ChatKindText(*filter.chatKind);
	} else if (filter.chat) {
		const auto i = ranges::find(
			state->list->rows(),
			*filter.chat,
			&Row::chat);
		return (i != end(state->list->rows()))
			? st::normalFont->elided(
				i->chatName,
				st::turkDownloaderPageChat)
			: QString();
	}
	return tr::lng_turk_downloader_all(tr::now);
}

void ApplyFilter(not_null<State*> state) {
	const auto &filter = state->filter;
	state->kind->setText(tr::lng_turk_downloader_type(
		tr::now,
		lt_value,
		(filter.kind
			? KindText(*filter.kind)
			: tr::lng_turk_downloader_all(tr::now))));
	state->chat->setText(tr::lng_turk_downloader_chat(
		tr::now,
		lt_value,
		ChatFilterText(state)));
	state->list->setFilter(filter);
}

void ShowKindMenu(not_null<State*> state) {
	state->menu = base::make_unique_q<Ui::PopupMenu>(
		state->kind,
		st::popupMenuWithIcons);
	const auto add = [&](
			const QString &text,
			const style::icon &icon,
			std::optional<MediaKind> kind) {
		::Menu::AddCheckedAction(state->menu.get(), text, [=] {
			state->filter.kind = kind;
			ApplyFilter(state);
		}, &icon, state->filter.kind == kind);
	};
	add(tr::lng_turk_downloader_all(tr::now), st::menuIconDownload, {});
	for (const auto kind : {
		MediaKind::Photo,
		MediaKind::Video,
		MediaKind::File,
		MediaKind::Music,
		MediaKind::Voice,
	}) {
		add(KindText(kind), KindIcon(kind), kind);
	}
	ShowMenu(state, state->kind);
}

void ShowChatMenu(not_null<State*> state) {
	state->menu = base::make_unique_q<Ui::PopupMenu>(
		state->chat,
		st::popupMenuWithIcons);
	const auto add = [&](
			const QString &text,
			const style::icon &icon,
			std::optional<ChatKind> kind,
			std::optional<ChatKey> chat) {
		const auto checked = (state->filter.chatKind == kind)
			&& (state->filter.chat == chat);
		::Menu::AddCheckedAction(state->menu.get(), text, [=] {
			state->filter.chatKind = kind;
			state->filter.chat = chat;
			ApplyFilter(state);
		}, &icon, checked);
	};
	add(tr::lng_turk_downloader_all(tr::now), st::menuIconDownload, {}, {});
	for (const auto kind : {
		ChatKind::User,
		ChatKind::Group,
		ChatKind::Channel,
		ChatKind::Bot,
	}) {
		add(ChatKindText(kind), ChatKindIcon(kind), kind, {});
	}
	auto added = base::flat_set<ChatKey>();
	for (const auto &row : state->list->rows()) {
		if (row.chatName.isEmpty() || !added.emplace(row.chat).second) {
			continue;
		} else if (added.size() == 1) {
			state->menu->addSeparator();
		}
		add(
			st::normalFont->elided(row.chatName, st::turkDownloaderPageChat),
			ChatKindIcon(row.chatKind),
			{},
			row.chat);
		if (added.size() == kMaxChatsInMenu) {
			break;
		}
	}
	ShowMenu(state, state->chat);
}

void SetupHeader(not_null<Ui::GenericBox*> box, not_null<State*> state) {
	const auto header = box->setPinnedToTopContent(
		object_ptr<Ui::RpWidget>(box));
	const auto tabs = Ui::CreateChild<Ui::SettingsSlider>(
		header.get(),
		st::defaultTabsSlider);
	tabs->setSections({
		tr::lng_turk_downloader_all(tr::now),
		tr::lng_turk_downloader_downloaded(tr::now),
		tr::lng_turk_downloader_queue(tr::now),
	});
	tabs->setActiveSectionFast(int(state->filter.tab));
	tabs->sectionActivated() | rpl::on_next([=](int index) {
		state->filter.tab = Tab(index);
		ApplyFilter(state);
	}, tabs->lifetime());

	state->kind = Ui::CreateChild<Ui::LinkButton>(header.get(), QString());
	state->kind->setClickedCallback([=] { ShowKindMenu(state); });
	state->chat = Ui::CreateChild<Ui::LinkButton>(header.get(), QString());
	state->chat->setClickedCallback([=] { ShowChatMenu(state); });

	const auto skip = st::turkDownloaderSkip;
	tabs->resizeToWidth(st::boxWideWidth);
	header->resize(
		st::boxWideWidth,
		tabs->height() + st::linkFont->height + 2 * skip);
	rpl::combine(
		header->widthValue(),
		state->kind->widthValue(),
		state->chat->widthValue()
	) | rpl::on_next([=](int width, int, int) {
		const auto top = tabs->height() + skip;
		tabs->resizeToWidth(width);
		tabs->moveToLeft(0, 0, width);
		state->kind->moveToLeft(st::boxRowPadding.left(), top, width);
		state->chat->moveToRight(st::boxRowPadding.right(), top, width);
	}, header->lifetime());
}

void RefreshButtons(not_null<Ui::GenericBox*> box, not_null<State*> state) {
	const auto list = state->list;
	const auto loading = list->hasShown(true);
	const auto downloaded = list->hasShown(false);
	const auto paused = list->hasShownPaused();
	const auto buttons = std::tuple(loading, downloaded, paused);
	if (state->buttons == buttons) {
		return;
	}
	state->buttons = buttons;
	box->clearButtons();
	box->addTopButton(st::boxTitleClose, [=] { box->closeBox(); });
	if (paused) {
		box->addButton(tr::lng_turk_downloader_start_all(), [=] {
			list->startShown();
		});
	} else {
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}
	if (loading) {
		box->addButton(tr::lng_turk_downloader_cancel_all(), [=] {
			list->cancelShown();
		});
	}
	if (downloaded && !paused) {
		box->addLeftButton(tr::lng_turk_downloader_delete_all(), [=] {
			list->deleteShown();
		}, st::attentionBoxButton);
	}
}

} // namespace

void PageBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller) {
	const auto state = box->lifetime().make_state<State>();

	box->setTitle(tr::lng_turk_downloader());
	box->setWidth(st::boxWideWidth);
	box->setMinHeight(st::turkDownloaderPageHeight);
	box->setMaxHeight(st::turkDownloaderPageHeight);

	state->list = box->addRow(
		object_ptr<List>(box, controller),
		style::margins());
	SetupHeader(box, state);
	ApplyFilter(state);

	state->list->closeRequests() | rpl::on_next([=] {
		box->closeBox();
	}, box->lifetime());
	rpl::single(rpl::empty) | rpl::then(
		state->list->refreshed()
	) | rpl::on_next([=] {
		RefreshButtons(box, state);
	}, box->lifetime());
}

} // namespace TurkDownloader
