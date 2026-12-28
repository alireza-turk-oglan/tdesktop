/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/message_shot_box.h"

#include "base/invoke_queued.h"
#include "core/file_utilities.h"
#include "data/data_groups.h"
#include "data/data_messages.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/view/history_view_context_menu.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "settings/settings_common.h"
#include "ui/chat/chat_style.h"
#include "ui/chat/chat_theme.h"
#include "ui/effects/path_shift_gradient.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/empty_userpic.h"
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

constexpr auto kExportRatio = 2;
constexpr auto kMaxImageSide = 32000; // QPainter breaks after 32767.

struct ShotOptions {
	bool background = true;
	bool date = true;
	bool reactions = true;
	bool badge = true;
};

[[nodiscard]] bool CanShotItem(not_null<HistoryItem*> item) {
	return item->isRegular()
		&& !item->isService()
		&& !item->isSponsored()
		&& !item->forbidsForward()
		&& !item->forbidsSaving()
		&& !HistoryView::ItemHasTtl(item)
		&& item->history()->peer->allowsForwarding();
}

[[nodiscard]] HistoryItemsList ResolveShotItems(
		not_null<Main::Session*> session,
		const MessageIdsList &ids) {
	auto result = HistoryItemsList();
	const auto add = [&](not_null<HistoryItem*> item) {
		if (!ranges::contains(result, item)) {
			result.push_back(item);
		}
	};
	for (const auto &id : ids) {
		const auto item = session->data().message(id);
		if (!item) {
			continue;
		} else if (const auto group = session->data().groups().find(item)) {
			for (const auto &part : group->items) {
				add(part);
			}
		} else {
			add(item);
		}
	}
	if (!ranges::all_of(result, CanShotItem)) {
		return {};
	}
	ranges::sort(result, ranges::less(), &HistoryItem::position);
	return result;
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

	void paintEvent(QPaintEvent *e) override;

	void setTheme(std::shared_ptr<Ui::ChatTheme> theme);
	void refreshBackground();
	void createViews();
	void layoutViews();
	void scheduleRefresh(bool recreate);
	void paintContent(QPainter &p, QRect clip);
	void paintBackground(QPainter &p, QRect clip);
	void paintUserpic(QPainter &p, Entry &entry);
	[[nodiscard]] bool shows(not_null<const Element*> view) const;

	const not_null<Main::Session*> _session;
	const std::unique_ptr<Ui::ChatStyle> _style;
	ShotOptions _options;
	const std::unique_ptr<ShotDelegate> _delegate;
	std::shared_ptr<Ui::ChatTheme> _theme;
	std::unique_ptr<Ui::ChatTheme> _background;
	std::vector<Entry> _entries;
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
	layoutViews();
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
	const auto ratio = (height() * kExportRatio <= kMaxImageSide)
		? kExportRatio
		: 1;
	if (_entries.empty() || height() * ratio > kMaxImageSide) {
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
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		paintContent(p, rect());
	}
	result.setDevicePixelRatio(1.);
	return result;
}

void ShotPreview::paintContent(QPainter &p, QRect clip) {
	if (_options.background) {
		paintBackground(p, clip);
	}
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
		paintUserpic(p, entry);
		p.translate(0, -entry.top);
	}
}

void ShotPreview::paintBackground(QPainter &p, QRect clip) {
	const auto tile = QSize(width(), st::messageShotTileHeight);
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
		Window::SectionWidget::PaintBackground(
			p,
			_background.get(),
			tile,
			QRect(QPoint(), tile),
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
	if (const auto from = view->displayFrom()) {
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
			} else if (image.save(path, "PNG")) {
				box->closeBox();
			} else {
				show->showToast(tr::lng_message_shot_failed(tr::now));
			}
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
			ResolveShotItems(session, ids),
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
		if (ResolveShotItems(session, ids).empty()) {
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
		|| ResolveShotItems(session, ids).empty()) {
		return;
	}
	menu->addAction(tr::lng_context_message_shot(tr::now), [=] {
		if (!ResolveShotItems(session, ids).empty()) {
			controller->show(Box(MessageShotBox, controller, ids));
		}
	}, &st::menuIconPhoto);
}
