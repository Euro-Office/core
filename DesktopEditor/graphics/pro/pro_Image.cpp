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

#include "../ImageFilesCache.h"

namespace NSImages
{
    namespace NSCacheImage
    {
        ICacheImage* Create(NSFonts::IApplicationFonts* pFonts, const std::wstring& sFile)
        {
            if (sFile.empty())
				return new CCacheImage(pFonts);
			return new CCacheImage(pFonts, sFile);
        }
    }

    namespace NSFilesCache
    {
        IImageFilesCache* Create(NSFonts::IApplicationFonts* pFonts)
        {
			return new CImageFilesCache(pFonts);
        }
    }
}

#include <jbig2enc.h>
#include <leptonica/allheaders.h>
namespace NSImages
{
    class CPixJbig2_private
    {
    public:
        Pix* m_pix;

    public:
        CPixJbig2_private()
        {
            m_pix = nullptr;
        }
    };

    CPixJbig2::CPixJbig2()
    {
        m_internal = new CPixJbig2_private();
    }
    CPixJbig2::~CPixJbig2()
    {
        Destroy();
        RELEASEOBJECT(m_internal);
    }

    bool CPixJbig2::Create(int width, int height, int depth)
    {
        m_internal->m_pix = pixCreate(width, height, depth);
        return (m_internal->m_pix) != nullptr;
    }

    void CPixJbig2::SetPixel(int x, int y, int val)
    {
        pixSetPixel(m_internal->m_pix, x, y, val);
    }

    void CPixJbig2::Destroy()
    {
        pixDestroy(&m_internal->m_pix);
        m_internal->m_pix = nullptr;
    }

    void* CPixJbig2::native()
    {
        return (void*)m_internal->m_pix;
    }

    class CJbig2Context_private
    {
    public:
        jbig2ctx* m_context;

    public:
        CJbig2Context_private()
        {
            m_context = nullptr;
        }
        ~CJbig2Context_private()
        {
        }
    };

    CJbig2Context::CJbig2Context()
    {
        m_internal = new CJbig2Context_private();
    }
    CJbig2Context::~CJbig2Context()
    {
        Destroy();
        RELEASEOBJECT(m_internal);
    }

    bool CJbig2Context::IsInit()
    {
        return m_internal->m_context != nullptr;
    }

    void CJbig2Context::Init(float thresh, float weight, int xres, int yres, bool full_headers, int refine_level)
    {
        m_internal->m_context = jbig2_init(thresh, weight, xres, yres, full_headers, refine_level);
    }

    BYTE* CJbig2Context::PagesComplete(int* const length)
    {
        return jbig2_pages_complete(m_internal->m_context, length);
    }

    BYTE* CJbig2Context::ProducePage(int page_no, int xres, int yres, int *const length)
    {
        return jbig2_produce_page(m_internal->m_context, page_no, xres, yres, length);
    }

    void CJbig2Context::AddPage(CPixJbig2* pix)
    {
        jbig2_add_page(m_internal->m_context, (Pix*)pix->native());
    }

    void CJbig2Context::Destroy()
    {
        if (!m_internal->m_context)
            return;

        jbig2_destroy(m_internal->m_context);
        m_internal->m_context = nullptr;
    }
}

