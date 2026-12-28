/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Storage {

struct TransferLimits {
	int startSessions = 1;
	int maxSessions = 8;
	int minDocumentPartSize = 0;
	crl::time fastUploadThreshold = 0;
	crl::time fastDownloadThreshold = 0;
};

[[nodiscard]] TransferLimits CurrentTransferLimits();

} // namespace Storage
