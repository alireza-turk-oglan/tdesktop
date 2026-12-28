/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "turk_downloader/turk_downloader.h"

#include "base/base_file_utilities.h"
#include "base/timer.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/file_utilities.h"
#include "core/mime_type.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_download_manager.h"
#include "data/data_file_origin.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "data/data_photo_media.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_saving.h"
#include "lang/lang_jalali.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "platform/platform_file_utilities.h"
#include "storage/storage_account.h"
#include "turk_downloader/turk_downloader_page.h"
#include "ui/layers/generic_box.h"
#include "ui/text/format_values.h"
#include "ui/text/text_utilities.h"
#include "ui/toast/toast.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/fork_options.h"
#include "ui/painter.h"
#include "window/window_controller.h"
#include "window/window_peer_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_turk_downloader.h"

#include <QtCore/QMimeData>

namespace TurkDownloader {
namespace {

constexpr auto kCheckInterval = crl::time(200);
constexpr auto kMaxRetries = 5;
constexpr auto kQueueLimit = 3;
constexpr auto kFirstRetryDelay = 2 * crl::time(1000);

enum class EntryState {
	Waiting,
	Loading,
	Copying,
	Done,
	Failed,
};

struct Entry {
	FullMsgId itemId;
	DocumentData *document = nullptr;
	PhotoData *photo = nullptr;
	std::shared_ptr<Data::PhotoMedia> photoMedia;
	QString name;
	TimeId date = 0;
	int64 size = 0;
	int64 ready = 0;
	EntryState state = EntryState::Waiting;
	QString replacedPath;
	crl::time retryAt = 0;
	int retries = 0;
	int version = 0;
	bool paused = false; // Waits for StartQueued().
	bool listed = false; // Will be added to the downloads by the manager.
};

[[nodiscard]] bool SavingAllowed(not_null<const HistoryItem*> item) {
	const auto media = item->media();
	if (!media
		|| media->webpage()
		|| item->isService()
		|| item->isSponsored()
		// || !AllowsContentSaving(item)
		|| !item->computeUnavailableReason().isEmpty()) {
		return false;
	} else if (const auto photo = media->photo()) {
		return !photo->isNull();
	}
	const auto document = media->document();
	return document && !document->isNull(); // && !document->forbidsFileSave()
}

[[nodiscard]] QString DateText(QDate date) {
	const auto day = Lang::ToCalendar(date);
	return u"%1-%2-%3"_q
		.arg(day.year, 4, 10, QChar('0'))
		.arg(day.month, 2, 10, QChar('0'))
		.arg(day.day, 2, 10, QChar('0'));
}

[[nodiscard]] QString DatedName(
		const QString &prefix,
		TimeId date,
		const QString &extension) {
	const auto parsed = base::unixtime::parse(date);
	return prefix
		+ '_'
		+ DateText(parsed.date())
		+ parsed.toString(u"_HH-mm-ss"_q)
		+ extension;
}

[[nodiscard]] QString DocumentName(
		not_null<DocumentData*> document,
		TimeId date) {
	const auto name = document->filename();
	if (!name.isEmpty() && !document->isVoiceMessage()) {
		return base::FileNameFromUserString(name);
	}
	const auto patterns = Core::MimeTypeForName(
		document->mimeString()).globPatterns();
	const auto extension = document->isVoiceMessage()
		? (document->hasMimeType(u"audio/mp3"_q) ? u".mp3"_q : u".ogg"_q)
		: patterns.isEmpty()
		? QString()
		: QString(patterns.front()).remove('*');
	const auto prefix = document->isVoiceMessage()
		? u"voice"_q
		: document->isVideoMessage()
		? u"video_message"_q
		: document->isVideoFile()
		? u"video"_q
		: u"file"_q;
	return DatedName(prefix, date, extension);
}

// Several batches can save to the folder of one day at the same time.
class UsedNames final {
public:
	explicit UsedNames(const QString &folder) : _folder(folder) {
	}
	~UsedNames();

	[[nodiscard]] QString add(const QString &name);

private:
	[[nodiscard]] static base::flat_set<QString> &All();
	[[nodiscard]] bool take(const QString &name);

	const QString _folder;
	std::vector<QString> _taken;

};

UsedNames::~UsedNames() {
	for (const auto &path : _taken) {
		All().remove(path);
	}
}

base::flat_set<QString> &UsedNames::All() {
	static auto result = base::flat_set<QString>();
	return result;
}

bool UsedNames::take(const QString &name) {
	const auto path = _folder + name;
	const auto key = path.toCaseFolded();
	if (QFileInfo::exists(path) || !All().emplace(key).second) {
		return false;
	}
	_taken.push_back(key);
	return true;
}

QString UsedNames::add(const QString &name) {
	const auto dot = name.lastIndexOf('.');
	const auto base = (dot > 0) ? name.left(dot) : name;
	const auto extension = (dot > 0) ? name.mid(dot) : QString();
	auto result = name;
	for (auto i = 2; !take(result); ++i) {
		result = base + u" (%1)"_q.arg(i) + extension;
	}
	return result;
}

void FillMedia(
		Entry &entry,
		not_null<HistoryItem*> item,
		UsedNames &used) {
	const auto photo = item->media()->photo();
	const auto document = photo ? nullptr : item->media()->document();
	entry.photo = photo;
	entry.document = document;
	entry.name = used.add(photo
		? DatedName(u"photo"_q, item->date(), u".jpg"_q)
		: DocumentName(document, item->date()));
	entry.size = photo
		? int64(photo->imageByteSize(Data::PhotoSize::Large))
		: document->size;
}

[[nodiscard]] std::vector<Entry> CollectEntries(
		not_null<Main::Session*> session,
		const MessageIdsList &ids,
		UsedNames &used) {
	auto items = HistoryItemsList();
	for (const auto &id : ids) {
		const auto item = session->data().message(id);
		if (item && CanDownload(item)) {
			items.push_back(item);
		}
	}
	ranges::sort(items, ranges::less(), [](not_null<HistoryItem*> item) {
		return std::pair(item->date(), item->fullId());
	});

	auto result = std::vector<Entry>();
	for (const auto &item : items) {
		const auto photo = item->media()->photo();
		const auto document = photo ? nullptr : item->media()->document();
		const auto already = photo
			? ranges::contains(result, photo, &Entry::photo)
			: ranges::contains(result, document, &Entry::document);
		if (already) {
			continue;
		}
		auto &entry = result.emplace_back();
		entry.itemId = item->fullId();
		entry.date = item->date();
		FillMedia(entry, item, used);
	}
	return result;
}

[[nodiscard]] QString DefaultBasePath(not_null<Main::Session*> session) {
	const auto path = Core::App().settings().downloadPath();
	return path.isEmpty()
		? File::DefaultDownloadPath(session)
		: (path == FileDialog::Tmp())
		? session->local().tempDirectory()
		: path;
}

[[nodiscard]] QString TodayFolder(const QString &basePath) {
	const auto today = base::unixtime::parse(base::unixtime::now()).date();
	return QDir(basePath).absoluteFilePath(
		u"Tg Downloader/"_q + DateText(today) + '/');
}

class Batch;

struct Queue {
	std::vector<std::weak_ptr<Batch>> batches;
	rpl::event_stream<> changes;
	rpl::event_stream<> progress;
};

[[nodiscard]] Queue &GlobalQueue() {
	static auto result = Queue();
	return result;
}

[[nodiscard]] bool IsActive(EntryState state) {
	return (state == EntryState::Loading) || (state == EntryState::Copying);
}

[[nodiscard]] bool IsFinished(EntryState state) {
	return (state == EntryState::Done) || (state == EntryState::Failed);
}

class Batch final : public std::enable_shared_from_this<Batch> {
public:
	Batch(
		not_null<Main::Session*> session,
		std::vector<Entry> entries,
		std::unique_ptr<UsedNames> usedNames,
		const QString &folder,
		int limit = 0);

	void start();
	int append(const MessageIdsList &ids);
	void startQueued(const base::flat_set<GlobalMsgId> &ids);
	bool cancel(GlobalMsgId id);

	[[nodiscard]] bool isQueueFor(
			not_null<Main::Session*> session,
			const QString &folder) const {
		return _limit
			&& !_finished.current()
			&& (_session == session)
			&& (_folder == folder);
	}
	void collectQueued(std::vector<QueuedFile> &to) const;

	[[nodiscard]] const std::vector<Entry> &entries() const {
		return _entries;
	}
	[[nodiscard]] int count(EntryState state) const;
	[[nodiscard]] float64 progress() const;
	[[nodiscard]] QString firstSavedPath() const;
	[[nodiscard]] QList<QUrl> savedFiles() const;
	[[nodiscard]] rpl::producer<> updates() const {
		return _updates.events();
	}
	[[nodiscard]] rpl::producer<bool> finishedValue() const {
		return _finished.value();
	}

private:
	void check();
	void check(Entry &entry, bool canStart);
	void restart(Entry &entry, not_null<HistoryItem*> item);
	void checkPhoto(Entry &entry);
	void checkDocument(Entry &entry);
	void copyFrom(Entry &entry, const QString &path);
	void done(Entry &entry);
	void failed(Entry &entry, bool cancelled = false);
	[[nodiscard]] QString path(const Entry &entry) const {
		return _folder + entry.name;
	}

	const not_null<Main::Session*> _session;
	const uint64 _sessionUniqueId = 0;
	const QString _folder;
	const int _limit = 0;
	std::vector<Entry> _entries;
	const std::unique_ptr<UsedNames> _usedNames;
	base::Timer _timer;
	rpl::event_stream<> _updates;
	rpl::variable<bool> _finished = false;
	rpl::lifetime _loading;

};

Batch::Batch(
	not_null<Main::Session*> session,
	std::vector<Entry> entries,
	std::unique_ptr<UsedNames> usedNames,
	const QString &folder,
	int limit)
: _session(session)
, _sessionUniqueId(session->uniqueId())
, _folder(folder)
, _limit(limit)
, _entries(std::move(entries))
, _usedNames(std::move(usedNames))
, _timer([=] { check(); }) {
	if (_limit) {
		for (auto &entry : _entries) {
			entry.paused = true;
		}
	}
}

void Batch::start() {
	// The session keeps the batch alive until everything is downloaded.
	_session->downloaderTaskFinished(
	) | rpl::on_next([strong = shared_from_this()] {
		strong->check();
	}, _loading);

	auto &batches = GlobalQueue().batches;
	batches.erase(
		ranges::remove_if(batches, &std::weak_ptr<Batch>::expired),
		end(batches));
	batches.push_back(weak_from_this());

	check();
	GlobalQueue().changes.fire({});
}

int Batch::append(const MessageIdsList &ids) {
	auto added = MessageIdsList();
	for (const auto &id : ids) {
		const auto i = ranges::find_if(_entries, [&](const Entry &entry) {
			return (entry.itemId == id) && !IsFinished(entry.state);
		});
		if (i == end(_entries)) {
			added.push_back(id);
		}
	}
	auto entries = CollectEntries(_session, added, *_usedNames);
	const auto result = int(entries.size());
	for (auto &entry : entries) {
		entry.paused = true;
		_entries.push_back(std::move(entry));
	}
	check();
	GlobalQueue().changes.fire({});
	return result;
}

void Batch::startQueued(const base::flat_set<GlobalMsgId> &ids) {
	auto changed = false;
	for (auto &entry : _entries) {
		if (entry.paused
			&& ids.contains(GlobalMsgId{ entry.itemId, _sessionUniqueId })) {
			entry.paused = false;
			changed = true;
		}
	}
	if (changed) {
		check();
		GlobalQueue().changes.fire({});
	}
}

bool Batch::cancel(GlobalMsgId id) {
	if (id.sessionUniqueId != _sessionUniqueId || _finished.current()) {
		return false;
	}
	const auto i = ranges::find_if(_entries, [&](const Entry &entry) {
		return (entry.itemId == id.itemId) && !IsFinished(entry.state);
	});
	if (i == end(_entries)) {
		return false;
	} else if (i->state == EntryState::Waiting) {
		i->state = EntryState::Failed;
	} else if (i->state == EntryState::Loading) {
		if (i->photo) {
			i->photo->cancel();
		} else {
			i->document->cancel();
		}
	}
	check();
	GlobalQueue().changes.fire({});
	return true;
}

void Batch::collectQueued(std::vector<QueuedFile> &to) const {
	if (_finished.current()) {
		return;
	}
	for (const auto &entry : _entries) {
		if (!IsFinished(entry.state)) {
			to.push_back({
				.id = { entry.itemId, _sessionUniqueId },
				.path = path(entry),
				.ready = entry.ready,
				.size = entry.size,
				.paused = entry.paused,
			});
		}
	}
}

int Batch::count(EntryState state) const {
	return int(ranges::count(_entries, state, &Entry::state));
}

float64 Batch::progress() const {
	auto ready = 0.;
	for (const auto &entry : _entries) {
		ready += (entry.state == EntryState::Done
			|| entry.state == EntryState::Failed
			|| entry.state == EntryState::Copying)
			? 1.
			: (entry.size > 0)
			? std::clamp(entry.ready / float64(entry.size), 0., 1.)
			: 0.;
	}
	return ready / _entries.size();
}

QString Batch::firstSavedPath() const {
	const auto i = ranges::find(_entries, EntryState::Done, &Entry::state);
	return (i != end(_entries)) ? path(*i) : _folder;
}

QList<QUrl> Batch::savedFiles() const {
	auto result = QList<QUrl>();
	for (const auto &entry : _entries) {
		if (entry.state == EntryState::Done
			&& QFileInfo::exists(path(entry))) {
			result.push_back(QUrl::fromLocalFile(path(entry)));
		}
	}
	return result;
}

void Batch::check() {
	if (_finished.current()) {
		return;
	}
	const auto strong = shared_from_this();
	const auto finishedBefore = int(ranges::count_if(
		_entries,
		IsFinished,
		&Entry::state));
	auto active = int(ranges::count_if(_entries, IsActive, &Entry::state));
	for (auto &entry : _entries) {
		const auto was = IsActive(entry.state) ? 1 : 0;
		check(entry, !_limit || active < _limit);
		active += (IsActive(entry.state) ? 1 : 0) - was;
	}
	_updates.fire({});
	const auto finished = int(ranges::count_if(
		_entries,
		IsFinished,
		&Entry::state));
	if (finished != finishedBefore) {
		GlobalQueue().changes.fire({});
	} else {
		GlobalQueue().progress.fire({});
	}
	if (finished == int(_entries.size())) {
		_timer.cancel();
		crl::on_main([strong] {}); // the caller can still be our timer
		_loading.destroy();
		_finished = true;
	} else if (ranges::all_of(_entries, [](const Entry &entry) {
		return entry.paused || IsFinished(entry.state);
	})) {
		_timer.cancel();
	} else if (!_timer.isActive()) {
		_timer.callEach(kCheckInterval);
	}
}

void Batch::check(Entry &entry, bool canStart) {
	const auto item = _session->data().message(entry.itemId);
	if (item && item->isEditingMedia()) {
		return;
	} else if (item && SavingAllowed(item)) {
		const auto photo = item->media()->photo();
		const auto document = photo ? nullptr : item->media()->document();
		if (entry.photo != photo || entry.document != document) {
			restart(entry, item);
		}
	} else if (entry.state == EntryState::Waiting) {
		entry.state = EntryState::Failed;
		return;
	}
	if (entry.state == EntryState::Waiting
		&& (entry.paused || !canStart || crl::now() < entry.retryAt)) {
		return;
	} else if (entry.state != EntryState::Waiting
		&& entry.state != EntryState::Loading) {
		return;
	} else if (entry.photo) {
		checkPhoto(entry);
	} else {
		checkDocument(entry);
	}
}

void Batch::restart(Entry &entry, not_null<HistoryItem*> item) {
	if (entry.state == EntryState::Done) {
		entry.replacedPath = path(entry);
	}
	FillMedia(entry, item, *_usedNames);
	entry.photoMedia = nullptr;
	entry.ready = 0;
	entry.state = EntryState::Waiting;
	entry.retryAt = 0;
	entry.retries = 0;
	entry.listed = false;
	++entry.version;
}

void Batch::checkPhoto(Entry &entry) {
	const auto photo = entry.photo;
	if (entry.state == EntryState::Waiting) {
		entry.state = EntryState::Loading;
		entry.photoMedia = photo->createMediaView();
		photo->clearFailed(Data::PhotoSize::Large);
		entry.photoMedia->wanted(Data::PhotoSize::Large, entry.itemId);
	}
	if (entry.photoMedia->loaded()) {
		if (entry.photoMedia->saveToFile(path(entry))) {
			done(entry);
		} else {
			failed(entry);
		}
	} else if (photo->loading()) {
		entry.ready = photo->loadOffset();
	} else {
		failed(entry, photo->cancelled()
			&& !photo->failed(Data::PhotoSize::Large));
	}
}

void Batch::checkDocument(Entry &entry) {
	const auto document = not_null(entry.document);
	const auto target = path(entry);
	const auto existing = document->filepath(true);
	if (!existing.isEmpty()) {
		if (existing == target) {
			done(entry);
		} else {
			copyFrom(entry, existing);
		}
		return;
	} else if (document->loading()
		&& !document->loadingFilePath().isEmpty()) {
		entry.ready = document->loadOffset();
		return;
	} else if (entry.state == EntryState::Loading) {
		if (document->loading()) {
			entry.ready = document->loadOffset();
		} else {
			failed(entry, document->cancelled()
				&& document->status != FileDownloadFailed);
		}
		return;
	}
	entry.state = EntryState::Loading;
	entry.listed = false;
	document->save(entry.itemId, target);
	if (document->loading() && !document->loadingFilePath().isEmpty()) {
		if (const auto item = _session->data().message(entry.itemId)) {
			Core::App().downloadManager().addLoading({
				.item = item,
				.document = document,
			});
			entry.listed = true;
		}
	}
}

void Batch::copyFrom(Entry &entry, const QString &path) {
	entry.state = EntryState::Copying;
	entry.listed = false;
	const auto index = int(&entry - _entries.data());
	const auto version = entry.version;
	const auto target = this->path(entry);
	const auto weak = weak_from_this();
	crl::async([=] {
		const auto success = QFile::copy(path, target);
		if (success) {
			Platform::File::PostprocessDownloaded(target);
		}
		crl::on_main([=] {
			const auto strong = weak.lock();
			if (!strong) {
				return;
			}
			auto &entry = strong->_entries[index];
			if (entry.version != version) {
				QFile::remove(target);
			} else if (success) {
				strong->done(entry);
			} else {
				strong->failed(entry);
			}
		});
	});
}

void Batch::done(Entry &entry) {
	entry.state = EntryState::Done;
	entry.photoMedia = nullptr;
	if (const auto replaced = base::take(entry.replacedPath)
		; !replaced.isEmpty()) {
		QFile::remove(replaced);
	}
	if (entry.photo && entry.date > 0) {
		auto file = QFile(path(entry));
		if (file.open(QIODevice::Append)) {
			file.setFileTime(
				base::unixtime::parse(entry.date),
				QFileDevice::FileModificationTime);
		}
	}
	const auto item = _session->data().message(entry.itemId);
	if (item && !entry.listed) {
		auto &manager = Core::App().downloadManager();
		manager.addLoaded({
			.item = item,
			.document = entry.document,
			.photo = entry.photo,
		}, path(entry), manager.computeNextStartDate());
	}
}

void Batch::failed(Entry &entry, bool cancelled) {
	entry.photoMedia = nullptr;
	entry.ready = 0;
	QFile::remove(path(entry));

	const auto item = _session->data().message(entry.itemId);
	if (cancelled
		|| !item
		|| !SavingAllowed(item)
		|| entry.retries == kMaxRetries) {
		entry.state = EntryState::Failed;
		return;
	}
	entry.state = EntryState::Waiting;
	entry.retryAt = crl::now() + (kFirstRetryDelay << entry.retries);
	++entry.retries;
}

[[nodiscard]] QString StatusText(const Entry &entry) {
	switch (entry.state) {
	case EntryState::Waiting:
	case EntryState::Copying: return u"..."_q;
	case EntryState::Loading: return (entry.size > 0)
		? Ui::FormatDownloadText(entry.ready, entry.size)
		: u"..."_q;
	case EntryState::Done: return (entry.size > 0)
		? Ui::FormatSizeText(entry.size)
		: QString();
	case EntryState::Failed: return tr::lng_turk_downloader_failed(tr::now);
	}
	Unexpected("State in StatusText.");
}

[[nodiscard]] QString SummaryText(not_null<const Batch*> batch) {
	const auto total = int(batch->entries().size());
	const auto done = batch->count(EntryState::Done);
	const auto failed = batch->count(EntryState::Failed);
	if (done + failed < total) {
		return tr::lng_turk_downloader_progress(
			tr::now,
			lt_ready,
			QString::number(done),
			lt_total,
			QString::number(total));
	}
	auto result = QStringList();
	if (done > 0) {
		result.push_back(tr::lng_turk_downloader_saved(
			tr::now,
			lt_count,
			done));
	}
	if (failed > 0) {
		result.push_back(tr::lng_turk_downloader_not_saved(
			tr::now,
			lt_count,
			failed));
	}
	return result.join(' ');
}

void SetupProgress(
		not_null<Ui::GenericBox*> box,
		const std::shared_ptr<Batch> &batch) {
	const auto line = box->addRow(object_ptr<Ui::RpWidget>(box));
	line->resize(0, st::turkDownloaderLine);
	line->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(line);
		auto hq = PainterHighQualityEnabler(p);
		const auto radius = line->height() / 2.;
		const auto full = QRectF(line->rect());
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgRipple);
		p.drawRoundedRect(full, radius, radius);
		p.setBrush(st::windowBgActive);
		p.setClipRect(QRectF(
			full.topLeft(),
			QSizeF(full.width() * batch->progress(), full.height())));
		p.drawRoundedRect(full, radius, radius);
	}, line->lifetime());
	batch->updates() | rpl::on_next([=] {
		line->update();
	}, line->lifetime());
}

void SetupList(
		not_null<Ui::GenericBox*> box,
		const std::shared_ptr<Batch> &batch) {
	const auto list = box->addRow(
		object_ptr<Ui::RpWidget>(box),
		style::margins(0, st::turkDownloaderSkip, 0, 0));
	const auto count = int(batch->entries().size());
	const auto row = st::turkDownloaderRow;
	list->resize(0, count * row);
	list->paintRequest() | rpl::on_next([=](QRect clip) {
		auto p = QPainter(list);
		const auto &font = st::normalFont;
		const auto left = st::boxRowPadding.left();
		const auto right = list->width() - st::boxRowPadding.right();
		const auto from = std::clamp(clip.top() / row, 0, count);
		const auto till = std::clamp(clip.bottom() / row + 1, 0, count);
		p.setFont(font);
		for (auto i = from; i != till; ++i) {
			const auto &entry = batch->entries()[i];
			const auto baseline = i * row
				+ (row - font->height) / 2
				+ font->ascent;
			const auto status = StatusText(entry);
			const auto statusLeft = right - font->width(status);
			p.setPen((entry.state == EntryState::Failed)
				? st::attentionButtonFg
				: st::windowSubTextFg);
			p.drawText(statusLeft, baseline, status);
			p.setPen(st::windowFg);
			p.drawText(left, baseline, font->elided(
				entry.name,
				statusLeft - left - st::turkDownloaderSkip,
				Qt::ElideMiddle));
		}
	}, list->lifetime());
	batch->updates() | rpl::on_next([=] {
		list->update();
	}, list->lifetime());
}

void SendAsZip(
		not_null<Window::SessionController*> controller,
		const QList<QUrl> &files,
		Fn<void()> sent) {
	const auto weak = base::make_weak(controller);
	auto chosen = [=](not_null<Data::Thread*> thread) {
		const auto strong = weak.get();
		if (!strong) {
			return false;
		}
		auto data = QMimeData();
		data.setUrls(files);
		data.setData(u"application/x-td-send-as-archive"_q, "1");
		return strong->content()->filesOrForwardDrop(thread, &data);
	};
	Window::ShowChooseRecipientBox(
		controller,
		std::move(chosen),
		tr::lng_turk_downloader_send_zip(),
		std::move(sent));
}

void DownloaderBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		std::shared_ptr<Batch> batch) {
	box->setTitle(tr::lng_turk_downloader());
	box->setWidth(st::boxWideWidth);

	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		rpl::single(rpl::empty) | rpl::then(
			batch->updates()
		) | rpl::map([=] { return SummaryText(batch.get()); }),
		st::boxLabel));
	box->addSkip(st::turkDownloaderSkip);
	SetupProgress(box, batch);
	SetupList(box, batch);

	batch->finishedValue() | rpl::on_next([=](bool finished) {
		box->clearButtons();
		box->addTopButton(st::boxTitleClose, [=] { box->closeBox(); });
		if (!finished) {
			box->addButton(tr::lng_turk_downloader_hide(), [=] {
				box->closeBox();
			});
		} else if (!batch->count(EntryState::Done)) {
			box->addButton(tr::lng_close(), [=] { box->closeBox(); });
		} else {
			box->addButton(tr::lng_turk_downloader_send_zip(), [=] {
				const auto files = batch->savedFiles();
				if (files.isEmpty()) {
					controller->showToast(
						tr::lng_turk_downloader_failed(tr::now));
					return;
				}
				SendAsZip(controller, files, crl::guard(box, [=] {
					box->closeBox();
				}));
			});
			box->addLeftButton(tr::lng_context_show_in_folder(), [=] {
				File::ShowInFolder(batch->firstSavedPath());
			});
		}
	}, box->lifetime());
}

void ShowFinishedToast(
		not_null<Window::SessionController*> controller,
		const std::shared_ptr<Batch> &batch) {
	const auto weak = base::make_weak(controller);
	const auto open = [=](const auto &...) {
		if (const auto strong = weak.get()) {
			strong->show(Box(DownloaderBox, strong, batch));
		}
		return false;
	};
	auto text = tr::marked(SummaryText(batch.get()));
	if (batch->count(EntryState::Done) > 0) {
		text.append(' ').append(tr::link(
			tr::lng_turk_downloader_send_zip(tr::now),
			u"internal:turk_downloader"_q));
	}
	controller->showToast({
		.text = std::move(text),
		.filter = open,
	});
}

void ShowQueuedToast(
		not_null<Window::SessionController*> controller,
		int count) {
	const auto weak = base::make_weak(controller);
	auto text = tr::marked(count
		? tr::lng_turk_downloader_queued(tr::now, lt_count, count)
		: tr::lng_turk_downloader_queued_already(tr::now));
	text.append(' ').append(tr::link(
		tr::lng_turk_downloader_open_queue(tr::now),
		u"internal:turk_downloader_queue"_q));
	controller->showToast({
		.text = std::move(text),
		.filter = [=](const auto &...) {
			if (const auto strong = weak.get()) {
				strong->show(Box(PageBox, strong));
			}
			return false;
		},
	});
}

void QueueInFolder(
		not_null<Window::SessionController*> controller,
		const MessageIdsList &ids,
		const QString &basePath) {
	const auto session = &controller->session();
	const auto folder = TodayFolder(basePath);
	for (const auto &weak : GlobalQueue().batches) {
		const auto batch = weak.lock();
		if (batch && batch->isQueueFor(session, folder)) {
			ShowQueuedToast(controller, batch->append(ids));
			return;
		}
	}
	auto usedNames = std::make_unique<UsedNames>(folder);
	auto entries = CollectEntries(session, ids, *usedNames);
	if (entries.empty()) {
		return;
	}
	if (basePath.isEmpty() || !QDir().mkpath(folder)) {
		controller->showToast(tr::lng_turk_downloader_no_folder(tr::now));
		return;
	}
	const auto count = int(entries.size());
	const auto batch = std::make_shared<Batch>(
		session,
		std::move(entries),
		std::move(usedNames),
		folder,
		kQueueLimit);
	ShowQueuedToast(controller, count);
	batch->finishedValue(
	) | rpl::filter(
		rpl::mappers::_1
	) | rpl::take(1) | rpl::on_next([=, raw = batch.get()] {
		ShowFinishedToast(controller, raw->shared_from_this());
	}, controller->lifetime());
	batch->start();
}

void StartInFolder(
		not_null<Window::SessionController*> controller,
		const MessageIdsList &ids,
		const QString &basePath) {
	const auto folder = TodayFolder(basePath);
	auto usedNames = std::make_unique<UsedNames>(folder);
	auto entries = CollectEntries(&controller->session(), ids, *usedNames);
	if (entries.empty()) {
		return;
	}
	if (basePath.isEmpty() || !QDir().mkpath(folder)) {
		controller->showToast(tr::lng_turk_downloader_no_folder(tr::now));
		return;
	}
	const auto batch = std::make_shared<Batch>(
		&controller->session(),
		std::move(entries),
		std::move(usedNames),
		folder);
	const auto box = controller->show(
		Box(DownloaderBox, controller, batch));
	batch->finishedValue(
	) | rpl::filter(
		rpl::mappers::_1
	) | rpl::take(1) | rpl::on_next([=, raw = batch.get()] {
		if (!box) {
			ShowFinishedToast(controller, raw->shared_from_this());
		}
	}, controller->lifetime());
	batch->start();
}

[[nodiscard]] bool CanDownloadAny(
		not_null<Main::Session*> session,
		const MessageIdsList &ids) {
	return ranges::any_of(ids, [&](const FullMsgId &id) {
		const auto item = session->data().message(id);
		return item && CanDownload(item);
	});
}

} // namespace

bool CanDownload(not_null<const HistoryItem*> item) {
	return Fork::Enabled(Fork::Option::TurkDownloader)
		&& SavingAllowed(item);
}

namespace {

void ChooseBasePath(
		not_null<Window::SessionController*> controller,
		Fn<void(const QString &)> done) {
	if (!Core::App().settings().askDownloadPath()) {
		done(DefaultBasePath(&controller->session()));
		return;
	}
	const auto path = Core::App().settings().downloadPath();
	FileDialog::GetFolder(
		controller->window().widget().get(),
		tr::lng_download_path_choose(tr::now),
		(path == FileDialog::Tmp()) ? QString() : path,
		crl::guard(controller, [=](const QString &result) {
			if (!result.isEmpty()) {
				done(result);
			}
		}));
}

} // namespace

void Start(
		not_null<Window::SessionController*> controller,
		const MessageIdsList &ids) {
	if (CanDownloadAny(&controller->session(), ids)) {
		ChooseBasePath(controller, [=](const QString &path) {
			StartInFolder(controller, ids, path);
		});
	}
}

void AddToQueue(
		not_null<Window::SessionController*> controller,
		const MessageIdsList &ids) {
	if (CanDownloadAny(&controller->session(), ids)) {
		ChooseBasePath(controller, [=](const QString &path) {
			QueueInFolder(controller, ids, path);
		});
	}
}

std::vector<QueuedFile> QueuedFiles() {
	auto result = std::vector<QueuedFile>();
	for (const auto &weak : GlobalQueue().batches) {
		if (const auto batch = weak.lock()) {
			batch->collectQueued(result);
		}
	}
	return result;
}

rpl::producer<> QueueChanges() {
	return GlobalQueue().changes.events();
}

rpl::producer<> QueueProgress() {
	return GlobalQueue().progress.events();
}

void StartQueued(const base::flat_set<GlobalMsgId> &ids) {
	for (const auto &weak : base::duplicate(GlobalQueue().batches)) {
		if (const auto batch = weak.lock()) {
			batch->startQueued(ids);
		}
	}
}

bool CancelQueued(GlobalMsgId id) {
	auto result = false;
	for (const auto &weak : base::duplicate(GlobalQueue().batches)) {
		const auto batch = weak.lock();
		if (batch && batch->cancel(id)) {
			result = true;
		}
	}
	return result;
}

Fn<void()> StartCallback(
		not_null<Window::SessionController*> controller,
		MessageIdsList ids,
		Fn<void()> started) {
	if (!CanDownloadAny(&controller->session(), ids)) {
		return nullptr;
	}
	return crl::guard(controller, [=] {
		Start(controller, ids);
		if (started) {
			started();
		}
	});
}

void AddMenuAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<Window::SessionController*> controller,
		MessageIdsList ids,
		Fn<void()> started) {
	auto callback = StartCallback(controller, ids, started);
	if (callback) {
		menu->addAction(
			tr::lng_turk_downloader(tr::now),
			std::move(callback),
			&st::menuIconDownload);
		menu->addAction(
			tr::lng_turk_downloader_add_to_queue(tr::now),
			crl::guard(controller, [=] {
				AddToQueue(controller, ids);
				if (started) {
					started();
				}
			}),
			&st::menuIconSchedule);
	}
}

} // namespace TurkDownloader
