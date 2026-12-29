/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef JP2_FILE_H
#define JP2_FILE_H

#include "../BgraFrame.h"

// JPEG 2000 images, JP2 files and raw codestreams, decoded with OpenJPEG
namespace NSJp2
{
	bool Open(CBgraFrame* pFrame, const BYTE* pBuffer, size_t nSize, bool bIsRGBA);
	bool Open(CBgraFrame* pFrame, const std::wstring& sFileName, bool bIsRGBA);
}

#endif // JP2_FILE_H
