/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "storage/storage_transfer_limits.h"

#include "mtproto/core_types.h"
#include "ui/fork_options.h"

namespace Storage {

TransferLimits CurrentTransferLimits() {
	if (!Fork::Enabled(Fork::Option::FastTransfers)) {
		return {
			.fastUploadThreshold = crl::time(1000),
			.fastDownloadThreshold = 8 * crl::time(1000),
		};
	}
	return {
		.startSessions = 4,
		.maxSessions = MTP::kMaxMediaDcCount,
		.minDocumentPartSize = 128 * 1024,
		.fastUploadThreshold = 4 * crl::time(1000),
		.fastDownloadThreshold = 4 * crl::time(1000),
	};
}

} // namespace Storage
