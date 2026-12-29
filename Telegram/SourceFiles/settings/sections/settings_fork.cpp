/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "settings/sections/settings_fork.h"

#include "base/options.h"
#include "chat_helpers/stickers_list_widget.h"
#include "core/application.h"
#include "lang/lang_jalali.h"
#include "lang/lang_keys.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/fork_options.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/ui_utility.h"
#include "window/window_session_controller.h"

#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

namespace Settings {
namespace {

using namespace Builder;
using Option = Fork::Option;

void AddToggle(
		SectionBuilder &builder,
		const QString &id,
		rpl::producer<QString> title,
		bool enabled,
		Fn<void(bool)> changed,
		QStringList keywords = {}) {
	const auto button = builder.addButton({
		.id = id,
		.title = std::move(title),
		.st = &st::settingsButtonNoIcon,
		.toggled = rpl::single(enabled),
		.keywords = std::move(keywords),
	});
	if (button) {
		button->toggledChanges(
		) | rpl::on_next(std::move(changed), button->lifetime());
	}
}

void AddToggle(
		SectionBuilder &builder,
		const QString &id,
		rpl::producer<QString> title,
		Option option,
		QStringList keywords = {}) {
	AddToggle(
		builder,
		id,
		std::move(title),
		Fork::Enabled(option),
		[=](bool enabled) { Fork::SetEnabled(option, enabled); },
		std::move(keywords));
}

void BuildPrivacy(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_settings_fork_privacy());
	AddToggle(
		builder,
		u"fork/hide_phones"_q,
		tr::lng_settings_fork_hide_phones(),
		Option::HidePhones,
		{ u"phone"_q, u"number"_q, u"hide"_q, u"spoiler"_q });
	builder.addSkip();
	builder.addDividerText(tr::lng_settings_fork_hide_phones_about());
}

void BuildCalendar(SectionBuilder &builder) {
	const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_settings_fork_date());
	AddToggle(
		builder,
		u"fork/jalali_calendar"_q,
		tr::lng_settings_jalali_calendar(),
		Lang::JalaliCalendar(),
		[=](bool enabled) {
			base::options::lookup<bool>(
				Lang::kOptionJalaliCalendar).set(enabled);
			controller->show(Ui::MakeConfirmBox({
				.text = tr::lng_settings_need_restart(),
				.confirmed = [] { Core::Restart(); },
				.confirmText = tr::lng_settings_restart_now(),
				.cancelText = tr::lng_settings_restart_later(),
			}));
		},
		{ u"date"_q, u"persian"_q, u"shamsi"_q, u"iran"_q });
	builder.addSkip();
	builder.addDividerText(tr::lng_settings_fork_date_about());
}

void BuildTransfers(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_settings_fork_transfers());
	AddToggle(
		builder,
		u"fork/fast_transfers"_q,
		tr::lng_settings_fork_fast_transfers(),
		Option::FastTransfers,
		{ u"speed"_q, u"boost"_q, u"network"_q });
	builder.addSkip();
	builder.addDividerText(tr::lng_settings_fork_fast_transfers_about());
}

void BuildMenus(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_settings_fork_menus());
	AddToggle(
		builder,
		u"fork/turk_downloader"_q,
		tr::lng_turk_downloader(),
		Option::TurkDownloader,
		{ u"download"_q, u"zip"_q, u"save"_q });
	AddToggle(
		builder,
		u"fork/copy_text_part"_q,
		tr::lng_context_copy_text_part(),
		Option::CopyTextPart,
		{ u"select"_q, u"digits"_q, u"numbers"_q });
	AddToggle(
		builder,
		u"fork/search_selected"_q,
		tr::lng_context_search_selected(),
		Option::SearchSelected,
		{ u"find"_q });
	AddToggle(
		builder,
		u"fork/copy_sticker"_q,
		tr::lng_context_copy_sticker(),
		Option::CopySticker,
		{ u"paste"_q });
	AddToggle(
		builder,
		u"fork/copy_emoji_id"_q,
		tr::lng_context_copy_emoji_id(),
		Option::CopyEmojiId,
		{ u"premium"_q, u"custom"_q });
	AddToggle(
		builder,
		u"fork/save_as_gif"_q,
		tr::lng_context_save_as_gif(),
		Option::SaveAsGif,
		{ u"animation"_q, u"download"_q });
	AddToggle(
		builder,
		u"fork/message_shot"_q,
		tr::lng_context_message_shot(),
		Option::MessageShot,
		{ u"screenshot"_q, u"picture"_q });
	AddToggle(
		builder,
		u"fork/message_details"_q,
		tr::lng_context_message_details(),
		Option::MessageDetails,
		{ u"info"_q });
	AddToggle(
		builder,
		u"fork/messages_from"_q,
		tr::lng_settings_fork_messages_from(),
		Option::MessagesFrom,
		{ u"group"_q, u"search"_q });
	AddToggle(
		builder,
		u"fork/member_info"_q,
		tr::lng_settings_fork_member_info(),
		Option::MemberInfo,
		{ u"admin"_q, u"rights"_q, u"permissions"_q });
	builder.addSkip();
}

void BuildMessages(SectionBuilder &builder) {
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_settings_fork_messages());
	AddToggle(
		builder,
		u"fork/forwards_count"_q,
		tr::lng_settings_fork_forwards_count(),
		Option::ForwardsCount,
		{ u"channel"_q, u"views"_q });
	AddToggle(
		builder,
		u"fork/high_quality_voice"_q,
		tr::lng_settings_fork_high_quality_voice(),
		Option::HighQualityVoice,
		{ u"audio"_q, u"bitrate"_q, u"record"_q });
	AddToggle(
		builder,
		u"fork/no_link_previews"_q,
		tr::lng_settings_fork_no_link_previews(),
		Option::NoLinkPreviews,
		{ u"url"_q, u"webpage"_q });
	AddToggle(
		builder,
		u"fork/stranger_links"_q,
		tr::lng_settings_fork_stranger_links(),
		Option::StrangerLinks,
		{ u"url"_q, u"unknown"_q, u"spam"_q, u"keyboard"_q });
	auto &stickers = base::options::lookup<bool>(
		ChatHelpers::kOptionUnlimitedRecentStickers);
	AddToggle(
		builder,
		u"fork/recent_stickers"_q,
		tr::lng_settings_fork_recent_stickers(),
		stickers.value(),
		[&stickers](bool enabled) { stickers.set(enabled); });
	builder.addSkip();
}

void BuildProfiles(SectionBuilder &builder) {
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_settings_fork_profiles());
	AddToggle(
		builder,
		u"fork/peer_ids"_q,
		tr::lng_settings_fork_peer_ids(),
		Option::PeerIds,
		{ u"id"_q });
	AddToggle(
		builder,
		u"fork/account_details"_q,
		tr::lng_settings_fork_account_details(),
		Option::AccountDetails,
		{ u"info"_q, u"json"_q });
	AddToggle(
		builder,
		u"fork/find_by_id"_q,
		tr::lng_settings_fork_find_by_id(),
		Option::FindById,
		{ u"search"_q, u"phone"_q });
	AddToggle(
		builder,
		u"fork/mutual_contacts"_q,
		tr::lng_settings_fork_mutual_contacts(),
		Option::MutualContacts);
	builder.addSkip();
}

class ForkSection : public Section<ForkSection> {
public:
	ForkSection(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent();

};

const auto kMeta = BuildHelper({
	.id = ForkSection::Id(),
	.parentId = MainId(),
	.title = &tr::lng_settings_fork,
	.icon = &st::menuIconCustomize,
}, [](SectionBuilder &builder) {
	BuildPrivacy(builder);
	BuildCalendar(builder);
	BuildTransfers(builder);
	BuildMenus(builder);
	BuildMessages(builder);
	BuildProfiles(builder);
});

ForkSection::ForkSection(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

rpl::producer<QString> ForkSection::title() {
	return tr::lng_settings_fork();
}

void ForkSection::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

} // namespace

Type ForkId() {
	return ForkSection::Id();
}

} // namespace Settings
