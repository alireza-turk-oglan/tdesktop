/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace MTP::details {

// Turns a DumpToText result with one value into indented JSON with the same
// order of fields. The constructor name is in "_", fields like "flags" are
// left out, as the dump already has what they say. Empty if it can't be read.
[[nodiscard]] QString DumpTextToJson(const QString &dump);

} // namespace MTP::details
