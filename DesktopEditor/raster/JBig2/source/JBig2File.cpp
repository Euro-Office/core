/*
 * Copyright (C) Ascensio System SIA, 2009-2026
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation, together with the
 * additional terms provided in the LICENSE file.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
 * details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
 *
 * You can contact Ascensio System SIA by email at info@onlyoffice.com
 * or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
 * LV-1050, Latvia, European Union.
 *
 * The interactive user interfaces in modified versions of the Program
 * are required to display Appropriate Legal Notices in accordance with
 * Section 5 of the GNU AGPL version 3.
 *
 * No trademark rights are granted under this License.
 *
 * All non-code elements of the Product, including illustrations,
 * icon sets, and technical writing content, are licensed under the
 * Creative Commons Attribution-ShareAlike 4.0 International License:
 * https://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 * This license applies only to such non-code elements and does not
 * modify or replace the licensing terms applicable to the Program's
 * source code, which remains licensed under the GNU Affero General
 * Public License v3.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */

// JBig2File.cpp : Implementation of CJBig2File


#include "JBig2File.h"

#include <jbig2enc.h>
#include <leptonica/allheaders.h>

#include "../../../common/File.h"

CJBig2File::CJBig2File()
{
	m_bDuplicateLineRemoval = false;
	m_bPDFMode				= true;
	m_bUpscale2x			= false;
	m_bUpscale4x			= false;
	m_nBwTreshold			= 188;
}

bool CJBig2File::MemoryToJBig2(unsigned char* pBufferBGRA ,int BufferSize, int nWidth, int nHeight, std::wstring sDstFileName, bool isBGRA)
{
	if ( NULL == pBufferBGRA )	return false;

	PIX *pSource = pixCreate( nWidth, nHeight, 32 );
	if ( !pSource )	return false;

	// 4 bytes per pixel, the alpha byte is ignored
	unsigned char *pSourceBuffer = pBufferBGRA;
	unsigned char ShiftR = isBGRA ? 2 : 0;
	unsigned char ShiftG = 1;
	unsigned char ShiftB = isBGRA ? 0 : 2;
	for ( int nY = 0; nY < nHeight; nY++ )
	{
		for ( int nX = 0; nX < nWidth; nX++, pSourceBuffer += 4 )
		{
			pixSetRGBPixel( pSource, nX, nY, pSourceBuffer[ ShiftR ], pSourceBuffer[ ShiftG ], pSourceBuffer[ ShiftB ] );
		}
	}

	PIX *pGray = pixConvertRGBToGrayFast( pSource );
	pixDestroy( &pSource );
	if ( !pGray )
		return false;

	PIX *pBinary = NULL;
	if ( m_bUpscale2x )
		pBinary = pixScaleGray2xLIThresh( pGray, m_nBwTreshold );
	else if ( m_bUpscale4x )
		pBinary = pixScaleGray4xLIThresh( pGray, m_nBwTreshold );
	else
		pBinary = pixThresholdToBinary( pGray, m_nBwTreshold );
	pixDestroy( &pGray );
	if ( !pBinary )
		return false;

	// Without the file header and the end-of-file segment in PDF mode
	int nLength = 0;
	uint8_t *pBuffer = jbig2_encode_generic( pBinary, !m_bPDFMode, 0, 0, m_bDuplicateLineRemoval, &nLength );
	pixDestroy( &pBinary );
	if ( !pBuffer )
		return false;

	bool bRes = false;
	NSFile::CFileBinary file;
	if ( file.CreateFileW( sDstFileName ) )
	{
		bRes = file.WriteFile( pBuffer, nLength );
		file.CloseFile();
	}
	free( pBuffer );

	return bRes;
}
