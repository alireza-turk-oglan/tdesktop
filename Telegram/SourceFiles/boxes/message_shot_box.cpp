/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/message_shot_box.h"

#include "base/invoke_queued.h"
#include "core/file_utilities.h"
#include "data/data_cloud_file.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_message_reactions.h"
#include "data/data_messages.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/history_item_saving.h"
#include "history/view/history_view_context_menu.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "settings/settings_common.h"
#include "ui/chat/chat_style.h"
#include "ui/chat/chat_theme.h"
#include "ui/animated_icon.h"
#include "ui/effects/path_shift_gradient.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/empty_userpic.h"
#include "ui/fork_export.h"
#include "ui/fork_options.h"
#include "ui/painter.h"
#include "ui/userpic_view.h"
#include "ui/vertical_list.h"
#include "window/section_widget.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_chat.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace {

using HistoryView::Element;

constexpr auto kExportWidth = 3840;
constexpr auto kMaxImageSide = 32000; // QPainter breaks after 32767.
constexpr auto kMaxBackgroundRatio = 4; // Its image has a limited size.
constexpr auto kBigUserpicSize = 640;

struct ShotOptions {
	bool background = true;
	bool date = true;
	bool reactions = true;
	bool badge = true;
};

// The largest ratio that fits, but not more than it takes to get 4K width.
// A multiple of the screen ratio, so that cached images scale evenly.
[[nodiscard]] int ComputeExportRatio(QSize size) {
	const auto step = style::DevicePixelRatio();
	const auto fits = [&](int ratio) {
		return std::max(size.width(), size.height()) * ratio <= kMaxImageSide;
	};
	auto result = step;
	while (size.width() * result < kExportWidth && fits(result + step)) {
		result += step;
	}
	return fits(result) ? result : fits(1) ? 1 : 0;
}

[[nodiscard]] ImageLocation BigUserpicLocation(not_null<PeerData*> peer) {
	const auto location = peer->userpicLocation();
	const auto file = std::get_if<StorageFileLocation>(
		&location.file().data);
	if (!file || file->type() != StorageFileLocation::Type::PeerPhoto) {
		return ImageLocation();
	}
	const auto self = peer->session().userId();
	return file->tl(self).match([&](
			const MTPDinputPeerPhotoFileLocation &data) {
		using Flag = MTPDinputPeerPhotoFileLocation::Flag;
		return ImageLocation(
			{ StorageFileLocation(
				file->dcId(),
				self,
				MTP_inputPeerPhotoFileLocation(
					MTP_flags(Flag::f_big),
					data.vpeer(),
					data.vphoto_id())) },
			kBigUserpicSize,
			kBigUserpicSize);
	}, [](const auto &) {
		return ImageLocation();
	});
}

class ShotDelegate final : public HistoryView::DefaultElementDelegate {
public:
	ShotDelegate(
		not_null<Ui::ChatStyle*> st,
		not_null<const ShotOptions*> options,
		Fn<void()> update)
	: _options(options)
	, _gradient(HistoryView::MakePathShiftGradient(st, std::move(update))) {
	}

	HistoryView::Context elementContext() override {
		return HistoryView::Context::MediaEditor;
	}
	bool elementAnimationsPaused() override {
		return true;
	}
	not_null<Ui::PathShiftGradient*> elementPathShiftGradient() override {
		return _gradient.get();
	}
	bool elementEditorShowsReactions() const override {
		return _options->reactions;
	}
	bool elementEditorShowsNameStatus() const override {
		return _options->badge;
	}
	bool elementEditorShowsFullDate() const override {
		return false;
	}

private:
	const not_null<const ShotOptions*> _options;
	const std::unique_ptr<Ui::PathShiftGradient> _gradient;

};

class ShotPreview final : public Ui::RpWidget {
public:
	ShotPreview(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		HistoryItemsList items,
		int width);
	~ShotPreview();

	void setOptions(ShotOptions options);
	[[nodiscard]] ShotOptions options() const {
		return _options;
	}
	[[nodiscard]] QImage render();
	[[nodiscard]] rpl::producer<> itemsRemoved() const {
		return _itemsRemoved.events();
	}

private:
	struct Entry {
		not_null<HistoryItem*> item;
		std::unique_ptr<Element> view;
		Ui::PeerUserpicView userpic;
		int top = 0;
	};
	struct BigUserpic {
		Data::CloudImage image;
		std::shared_ptr<QImage> view;
	};
	struct BigReaction {
		std::shared_ptr<Data::DocumentMedia> media;
		bool wholeFrame = false;
		QImage image;
	};

	void paintEvent(QPaintEvent *e) override;

	void setTheme(std::shared_ptr<Ui::ChatTheme> theme);
	void refreshBackground();
	void createViews();
	void layoutViews();
	void scheduleRefresh(bool recreate);
	void paintContent(QPainter &p, QRect clip);
	void paintBackground(QPainter &p, QRect clip);
	void paintViews(QPainter &p, QRect clip, bool userpics);
	void paintUserpic(QPainter &p, Entry &entry);
	[[nodiscard]] bool paintBigUserpic(
		QPainter &p,
		not_null<PeerData*> peer,
		QRect rect);
	void loadBigImages();
	void loadBigUserpic(not_null<PeerData*> peer);
	[[nodiscard]] QImage bigReaction(const QString &emoji);
	[[nodiscard]] bool shows(not_null<const Element*> view) const;

	const not_null<Main::Session*> _session;
	const std::unique_ptr<Ui::ChatStyle> _style;
	ShotOptions _options;
	const std::unique_ptr<ShotDelegate> _delegate;
	std::shared_ptr<Ui::ChatTheme> _theme;
	std::unique_ptr<Ui::ChatTheme> _background;
	std::vector<Entry> _entries;
	base::flat_map<
		not_null<PeerData*>,
		std::unique_ptr<BigUserpic>> _bigUserpics;
	base::flat_map<QString, BigReaction> _bigReactions;
	bool _refreshScheduled = false;
	bool _recreateScheduled = false;
	rpl::event_stream<> _itemsRemoved;
	rpl::lifetime _themeLifetime;
	rpl::lifetime _backgroundLifetime;

};

ShotPreview::ShotPreview(
	QWidget *parent,
	not_null<Window::SessionController*> controller,
	HistoryItemsList items,
	int width)
: RpWidget(parent)
, _session(&controller->session())
, _style(std::make_unique<Ui::ChatStyle>(_session->colorIndicesValue()))
, _delegate(std::make_unique<ShotDelegate>(
	_style.get(),
	&_options,
	[=] { update(); })) {
	Expects(!items.empty());

	_entries.reserve(items.size());
	for (const auto &item : items) {
		_entries.push_back({ .item = item });
	}

	resize(width, 0);

	Window::ChatThemeValueFromPeer(
		controller,
		items.front()->history()->peer
	) | rpl::on_next([=](std::shared_ptr<Ui::ChatTheme> theme) {
		setTheme(std::move(theme));
	}, lifetime());

	const auto data = &_session->data();
	data->viewRepaintRequest(
	) | rpl::on_next([=](const Data::RequestViewRepaint &request) {
		if (shows(request.view)) {
			update();
		}
	}, lifetime());

	data->viewResizeRequest(
	) | rpl::on_next([=](not_null<Element*> view) {
		if (shows(view)) {
			scheduleRefresh(false);
		}
	}, lifetime());

	data->itemViewRefreshRequest(
	) | rpl::on_next([=](not_null<const HistoryItem*> item) {
		if (ranges::contains(_entries, item.get(), &Entry::item)) {
			scheduleRefresh(true);
		}
	}, lifetime());

	data->itemRemoved(
	) | rpl::on_next([=](not_null<const HistoryItem*> item) {
		if (ranges::contains(_entries, item.get(), &Entry::item)) {
			_entries.clear();
			_itemsRemoved.fire({});
		}
	}, lifetime());

	data->peerDecorationsUpdated(
	) | rpl::on_next([=] { update(); }, lifetime());

	_session->downloaderTaskFinished(
	) | rpl::on_next([=] { update(); }, lifetime());

	createViews();
}

ShotPreview::~ShotPreview() {
	_entries.clear();
}

void ShotPreview::setTheme(std::shared_ptr<Ui::ChatTheme> theme) {
	_theme = std::move(theme);
	_style->apply(_theme.get());
	refreshBackground();

	_themeLifetime.destroy();
	_theme->repaintBackgroundRequests(
	) | rpl::on_next([=] {
		if (_background->background() != _theme->background()) {
			refreshBackground();
		}
	}, _themeLifetime);
}

void ShotPreview::refreshBackground() {
	// The theme caches one size, so the chat behind keeps its own copy.
	_backgroundLifetime.destroy();
	_background = std::make_unique<Ui::ChatTheme>();
	_background->setBackground(base::duplicate(_theme->background()));
	_background->setBubblesBackground(_theme->bubblesBackgroundPrepared());
	_background->finishCreateOnMain();
	_background->repaintBackgroundRequests(
	) | rpl::on_next([=] { update(); }, _backgroundLifetime);
	update();
}

void ShotPreview::setOptions(ShotOptions options) {
	_options = options;
	createViews();
}

void ShotPreview::createViews() {
	for (auto &entry : _entries) {
		entry.view = nullptr;
	}
	auto previous = (Element*)(nullptr);
	for (auto &entry : _entries) {
		entry.view = entry.item->createView(_delegate.get());
		const auto view = entry.view.get();
		if (view->isHidden()) {
			continue;
		}
		const auto newDay = !previous
			|| (previous->dateTime().date() != view->dateTime().date());
		view->setDisplayDate(_options.date && newDay);
		if (previous) {
			const auto attached = !newDay
				&& view->computeIsAttachToPrevious(previous);
			previous->setAttachToNext(attached, view);
			view->setAttachToPrevious(attached, previous);
		}
		previous = view;
	}
	loadBigImages();
	layoutViews();
}

void ShotPreview::loadBigImages() {
	const auto &reactions = _session->data().reactions().list(
		Data::Reactions::Type::All);
	for (const auto &entry : _entries) {
		const auto view = entry.view.get();
		if (view->isHidden()) {
			continue;
		} else if (const auto from = view->displayFrom()
			; from && view->displayFromPhoto()) {
			loadBigUserpic(from);
		}
		for (const auto &reaction : entry.item->reactions()) {
			const auto emoji = reaction.id.emoji();
			if (emoji.isEmpty() || _bigReactions.contains(emoji)) {
				continue;
			}
			const auto i = ranges::find(
				reactions,
				reaction.id,
				&Data::Reaction::id);
			if (i == end(reactions)) {
				continue;
			}
			const auto document = i->centerIcon
				? not_null(i->centerIcon)
				: i->selectAnimation;
			auto media = document->createMediaView();
			media->checkStickerLarge();
			_bigReactions.emplace(emoji, BigReaction{
				.media = std::move(media),
				.wholeFrame = (i->centerIcon != nullptr),
			});
		}
	}
}

void ShotPreview::loadBigUserpic(not_null<PeerData*> peer) {
	if (_bigUserpics.contains(peer)) {
		return;
	}
	const auto location = BigUserpicLocation(peer);
	if (!location.valid()) {
		return;
	}
	auto big = std::make_unique<BigUserpic>();
	big->image.set(_session, ImageWithLocation{ .location = location });
	big->view = big->image.createView();
	big->image.load(_session, peer->userpicOrigin());
	_bigUserpics.emplace(peer, std::move(big));
}

QImage ShotPreview::bigReaction(const QString &emoji) {
	const auto i = _bigReactions.find(emoji);
	if (i == end(_bigReactions)) {
		return QImage();
	}
	auto &big = i->second;
	const auto size = st::reactionInlineImage * Fork::PaintRatio();
	if (big.image.width() == size) {
		return big.image;
	} else if (!big.media->loaded()) {
		return QImage();
	}
	const auto inner = big.wholeFrame ? size : (size / 2);
	const auto icon = Ui::MakeAnimatedIcon({
		.generator = Data::DocumentIconFrameGenerator(big.media),
		.sizeOverride = QSize(inner, inner) / style::DevicePixelRatio(),
	});
	const auto frame = icon->frame(QColor());
	if (frame.isNull()) {
		return QImage();
	}
	big.image = QImage(size, size, QImage::Format_ARGB32_Premultiplied);
	big.image.fill(Qt::transparent);
	{
		auto p = QPainter(&big.image);
		auto hq = PainterHighQualityEnabler(p);
		const auto skip = (size - inner) / 2;
		p.drawImage(QRect(skip, skip, inner, inner), frame);
	}
	return big.image;
}

void ShotPreview::layoutViews() {
	auto top = st::messageShotSkip;
	for (auto &entry : _entries) {
		entry.top = top;
		if (entry.view && !entry.view->isHidden()) {
			entry.view->initDimensions();
			top += entry.view->resizeGetHeight(width());
		}
	}
	resize(width(), top + st::messageShotSkip);
	update();
}

void ShotPreview::scheduleRefresh(bool recreate) {
	_recreateScheduled |= recreate;
	if (std::exchange(_refreshScheduled, true)) {
		return;
	}
	InvokeQueued(this, [=] {
		_refreshScheduled = false;
		if (std::exchange(_recreateScheduled, false)) {
			createViews();
		} else {
			layoutViews();
		}
	});
}

bool ShotPreview::shows(not_null<const Element*> view) const {
	return ranges::any_of(_entries, [&](const Entry &entry) {
		return entry.view.get() == view;
	});
}

void ShotPreview::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	paintContent(p, e->rect());
}

QImage ShotPreview::render() {
	const auto ratio = ComputeExportRatio(size());
	if (_entries.empty() || !ratio) {
		return QImage();
	}
	auto result = QImage(
		size() * ratio,
		QImage::Format_ARGB32_Premultiplied);
	if (result.isNull()) {
		return result;
	}
	result.setDevicePixelRatio(ratio);
	result.fill(Qt::transparent);

	const auto scope = Fork::ExportScope(ratio, [=](const QString &emoji) {
		return bigReaction(emoji);
	});
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		paintContent(p, rect());
	}
	if (Fork::Exporting()) {
		Fork::RepaintExportEmoji(result, [=](QPainter &p) {
			paintViews(p, rect(), false);
		});
	}
	result.setDevicePixelRatio(1.);
	return result;
}

void ShotPreview::paintContent(QPainter &p, QRect clip) {
	if (_options.background) {
		paintBackground(p, clip);
	}
	paintViews(p, clip, true);
}

void ShotPreview::paintViews(QPainter &p, QRect clip, bool userpics) {
	auto context = _background->preparePaintContext(
		_style.get(),
		rect(),
		rect(),
		clip,
		true);
	for (auto &entry : _entries) {
		const auto view = entry.view.get();
		if (!view || view->isHidden()) {
			continue;
		}
		const auto geometry = QRect(0, entry.top, width(), view->height());
		if (!geometry.intersects(clip)) {
			continue;
		}
		p.translate(0, entry.top);
		auto local = context.translated(0, -entry.top);
		local.outbg = view->hasOutLayout();
		view->draw(p, local);
		if (const auto date = view->Get<HistoryView::DateBadge>()) {
			date->paint(p, _style.get(), 0, width(), false);
		}
		if (userpics) {
			paintUserpic(p, entry);
		}
		p.translate(0, -entry.top);
	}
}

void ShotPreview::paintBackground(QPainter &p, QRect clip) {
	const auto tile = QSize(width(), st::messageShotTileHeight);
	const auto scale = (Fork::Exporting() && !_theme->background().tile)
		? std::max(
			std::min(Fork::PaintRatio(), kMaxBackgroundRatio)
				/ style::DevicePixelRatio(),
			1)
		: 1;

	// A fresh theme prepares its image for the size of the first paint.
	auto large = std::unique_ptr<Ui::ChatTheme>();
	if (scale > 1) {
		large = std::make_unique<Ui::ChatTheme>();
		large->setBackground(base::duplicate(_theme->background()));
		large->finishCreateOnMain();
	}
	const auto theme = large ? large.get() : _background.get();
	const auto count = (height() + tile.height() - 1) / tile.height();
	for (auto i = 0; i != count; ++i) {
		const auto top = i * tile.height();
		const auto part = QRect(QPoint(0, top), tile) & rect();
		if (!part.intersects(clip)) {
			continue;
		}
		p.save();
		p.setClipRect(part, Qt::IntersectClip);
		if (i % 2) {
			// Every second tile is mirrored, that way no seams are visible.
			p.translate(0, top + tile.height());
			p.scale(1., -1.);
		} else {
			p.translate(0, top);
		}
		p.scale(1. / scale, 1. / scale);
		Window::SectionWidget::PaintBackground(
			p,
			theme,
			tile * scale,
			QRect(QPoint(), tile * scale),
			true);
		p.restore();
	}
}

void ShotPreview::paintUserpic(QPainter &p, Entry &entry) {
	const auto view = entry.view.get();
	if (!view->displayFromPhoto()) {
		return;
	}
	const auto size = st::msgPhotoSize;
	const auto left = st::historyPhotoLeft;
	const auto top = view->height() - view->marginBottom() - size;
	const auto from = view->displayFrom();
	if (from && paintBigUserpic(p, from, { left, top, size, size })) {
		return;
	} else if (from) {
		from->paintUserpicLeft(p, entry.userpic, left, top, width(), size);
	} else if (const auto info = entry.item->displayHiddenSenderInfo()) {
		if (info->customUserpic.empty()) {
			info->emptyUserpic.paintCircle(p, left, top, width(), size);
		} else if (!info->paintCustomUserpic(
				p,
				entry.userpic,
				left,
				top,
				width(),
				size)) {
			info->customUserpic.load(_session, entry.item->fullId());
		}
	}
}

bool ShotPreview::paintBigUserpic(
		QPainter &p,
		not_null<PeerData*> peer,
		QRect rect) {
	const auto i = Fork::Exporting()
		? _bigUserpics.find(peer)
		: end(_bigUserpics);
	if (i == end(_bigUserpics) || i->second->view->isNull()) {
		return false;
	}
	auto view = Ui::PeerUserpicView();
	Ui::ValidateUserpicCache(
		view,
		i->second->view.get(),
		nullptr,
		rect.width() * Fork::PaintRatio(),
		peer->userpicShape());
	p.drawImage(rect, view.cached);
	return true;
}

void SaveShot(
		not_null<Ui::GenericBox*> box,
		std::shared_ptr<Ui::Show> show,
		QImage image) {
	FileDialog::GetWritePath(
		box.get(),
		tr::lng_message_shot_title(tr::now),
		u"PNG Image (*.png);;"_q + FileDialog::AllFilesFilter(),
		filedialogDefaultName(u"shot"_q, u".png"_q),
		crl::guard(box, [=](QString &&path) {
			if (path.isEmpty()) {
				return;
			}
			// Large images take seconds to compress.
			box->closeBox();
			crl::async([=] {
				if (!image.save(path, "PNG")) {
					crl::on_main([=] {
						show->showToast(
							tr::lng_message_shot_failed(tr::now));
					});
				}
			});
		}));
}

void MessageShotBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		MessageIdsList ids) {
	const auto session = &controller->session();
	box->setTitle(tr::lng_message_shot_title());
	const auto width = std::min(
		st::messageShotWidth,
		controller->content()->width());
	box->setWidth(width);

	const auto preview = box->addRow(
		object_ptr<ShotPreview>(
			box,
			controller,
			ResolveItemsForSaving(session, ids),
			width),
		style::margins());
	preview->itemsRemoved() | rpl::on_next([=] {
		box->closeBox();
	}, box->lifetime());

	const auto switches = box->setPinnedToBottomContent(
		object_ptr<Ui::VerticalLayout>(box));
	const auto addSwitch = [&](
			rpl::producer<QString> text,
			bool ShotOptions::*field) {
		const auto button = switches->add(object_ptr<Ui::SettingsButton>(
			switches,
			std::move(text),
			st::settingsButtonNoIcon));
		button->toggleOn(rpl::single(preview->options().*field));
		button->toggledChanges() | rpl::on_next([=](bool value) {
			auto options = preview->options();
			options.*field = value;
			preview->setOptions(options);
		}, button->lifetime());
	};
	Ui::AddSkip(switches);
	addSwitch(tr::lng_message_shot_background(), &ShotOptions::background);
	addSwitch(tr::lng_message_shot_date(), &ShotOptions::date);
	addSwitch(tr::lng_message_shot_reactions(), &ShotOptions::reactions);
	addSwitch(tr::lng_message_shot_badge(), &ShotOptions::badge);

	const auto show = controller->uiShow();
	const auto prepare = [=] {
		if (ResolveItemsForSaving(session, ids).empty()) {
			box->closeBox();
			return QImage();
		}
		auto result = preview->render();
		if (result.isNull()) {
			show->showToast(tr::lng_message_shot_too_large(tr::now));
		}
		return result;
	};
	box->addButton(tr::lng_message_shot_save(), [=] {
		if (auto image = prepare(); !image.isNull()) {
			SaveShot(box, show, std::move(image));
		}
	});
	box->addButton(tr::lng_message_shot_copy(), [=] {
		if (auto image = prepare(); !image.isNull()) {
			QGuiApplication::clipboard()->setImage(image);
			show->showToast(tr::lng_message_shot_copied(tr::now));
		}
	});
	box->addTopButton(st::boxTitleClose, [=] { box->closeBox(); });
}

} // namespace

void AddMessageShotAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<Window::SessionController*> controller,
		MessageIdsList ids) {
	const auto session = &controller->session();
	if (!Fork::Enabled(Fork::Option::MessageShot)
		|| ResolveItemsForSaving(session, ids).empty()) {
		return;
	}
	menu->addAction(tr::lng_context_message_shot(tr::now), [=] {
		if (!ResolveItemsForSaving(session, ids).empty()) {
			controller->show(Box(MessageShotBox, controller, ids));
		}
	}, &st::menuIconPhoto);
}
