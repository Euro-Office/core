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

#include "../graphics.h"
#include "../../graphics/pro/Image.h"
#include <map>
#include "../../../Common/Network/FileTransporter/include/FileTransporter.h"
#include "./server_file_check.h"
#include "./NativeControlEmbed.h"

// APPLICATION INFO
class CGraphicsAppImage_private
{
public:
	NSFonts::IApplicationFonts* m_pFonts;
	NSImages::IImageFilesCache* m_pImageCache;
	std::wstring m_sFontsDirectory;
	std::wstring m_sImagesDirectory;
	std::wstring m_sThemesDirectory;
	bool m_bIsRgba;

	std::map<std::wstring, std::wstring> m_mapDownloads;

	CGraphicsAppImage_private()
	{
		m_pFonts = nullptr;
		m_pImageCache = nullptr;
		m_sFontsDirectory = L"";
		m_sImagesDirectory = L"";
		m_sThemesDirectory = L"";
		m_bIsRgba = false;
	}
	~CGraphicsAppImage_private()
	{
		RELEASEINTERFACE(m_pFonts);
		RELEASEINTERFACE(m_pImageCache);

		for (std::map<std::wstring, std::wstring>::iterator i = m_mapDownloads.begin(); i != m_mapDownloads.end(); i++)
		{
			std::wstring sTmp = i->second;
			if (NSFile::CFileBinary::Exists(sTmp))
				NSFile::CFileBinary::Remove(sTmp);
		}
	}

	bool IsNeedDownload(const std::wstring& sUrl)
	{
		return (0 == sUrl.find(L"www.")) ||
			(0 == sUrl.find(L"http://")) ||
			(0 == sUrl.find(L"https://"));
	}

	std::wstring GetImagePath(const std::wstring& sUrl)
	{
		std::map<std::wstring, std::wstring>::iterator find = m_mapDownloads.find(sUrl);
		if (find != m_mapDownloads.end())
			return find->second;

		NSNetwork::NSFileTransport::CFileDownloader oDownloader(sUrl, false);

		std::wstring sTmpFile = NSFile::CFileBinary::CreateTempFileWithUniqueName(NSFile::CFileBinary::GetTempPath(), L"IMG");
		if (NSFile::CFileBinary::Exists(sTmpFile))
			NSFile::CFileBinary::Remove(sTmpFile);
		sTmpFile = sTmpFile + L".png";

		oDownloader.SetFilePath(sTmpFile);
		oDownloader.Start(0);
		while ( oDownloader.IsRunned() )
		{
			NSThreads::Sleep( 10 );
		}
		bool bIsDownloaded = oDownloader.IsFileDownloaded();

		if (bIsDownloaded)
		{
			m_mapDownloads.insert(std::pair<std::wstring, std::wstring>(sUrl, sTmpFile));
			return sTmpFile;
		}

		return sUrl;
	}

	// True when sPath is the file a download of sUrl was saved to. After a
	// failed download GetImagePath returns sUrl itself.
	bool IsDownloadedFile(const std::wstring& sUrl, const std::wstring& sPath)
	{
		std::map<std::wstring, std::wstring>::iterator find = m_mapDownloads.find(sUrl);
		return find != m_mapDownloads.end() && find->second == sPath;
	}
};

CGraphicsAppImage::CGraphicsAppImage()
{
	m_internal = new CGraphicsAppImage_private();
}
CGraphicsAppImage::~CGraphicsAppImage()
{
	delete m_internal;
}

void CGraphicsAppImage::SetFontsDirectory(const std::wstring& dir)
{
	m_internal->m_sFontsDirectory = dir;
}
std::wstring CGraphicsAppImage::GetFontsDirectory()
{
	return m_internal->m_sFontsDirectory;
}

void CGraphicsAppImage::SetImagesDirectory(const std::wstring& dir)
{
	m_internal->m_sImagesDirectory = dir;
}
std::wstring CGraphicsAppImage::GetImagesDirectory()
{
	return m_internal->m_sImagesDirectory;
}

void CGraphicsAppImage::SetThemesDirectory(const std::wstring& dir)
{
	m_internal->m_sThemesDirectory = dir;
}
std::wstring CGraphicsAppImage::GetThemesDirectory()
{
	return m_internal->m_sThemesDirectory;
}

void CGraphicsAppImage::SetFonts(NSFonts::IApplicationFonts* fonts)
{
	m_internal->m_pFonts = fonts;
	ADDREFINTERFACE(fonts);
}
NSFonts::IApplicationFonts* CGraphicsAppImage::GetFonts()
{
	return m_internal->m_pFonts;
}
void CGraphicsAppImage::SetImageCache(NSImages::IImageFilesCache* cache)
{
	RELEASEINTERFACE(m_internal->m_pImageCache);
	m_internal->m_pImageCache = cache;
	ADDREFINTERFACE(cache);
}
NSImages::IImageFilesCache* CGraphicsAppImage::GetImageCache()
{
	return m_internal->m_pImageCache;
}

void CGraphicsAppImage::SetRgba(const bool& isRgba)
{
	m_internal->m_bIsRgba = isRgba;
}
bool CGraphicsAppImage::GetRgba()
{
	return m_internal->m_bIsRgba;
}

unsigned char* CGraphicsAppImage::GetBits(int&  /*w*/, int&  /*h*/)
{
	return nullptr;
}
unsigned char* CGraphicsAppImage::AllocBits(const int& w, const int& h)
{
	return new unsigned char[static_cast<size_t>(4) * w * h];
}

// APPLICATION INFO END

namespace
{
	// On a server graphics use only files below the images folder, which the
	// host sets to the media folder of the job. Off a server every file.

	// The file CGraphics draws for an image name: the name as it is when such
	// a file exists, else the name below the themes or images folder.
	std::wstring GetImageFile(CGraphicsAppImage* pAppImage, const std::wstring& sName)
	{
		if (NSFile::CFileBinary::Exists(sName))
			return sName;
		return (0 == sName.find(L"theme") ? pAppImage->GetThemesDirectory() : pAppImage->GetImagesDirectory()) + L'/' + sName;
	}

	bool CanReadImage(CGraphicsAppImage* pAppImage, const std::wstring& sName)
	{
		if (!NSServerFileAccess::IsServer())
			return true;
		return pAppImage && NSServerFileAccess::IsInsideFolder(pAppImage->GetImagesDirectory(), GetImageFile(pAppImage, sName));
	}

	// The files CGraphics::put_brushTexture (graphics.cpp) uses for an image
	// name other than a data: URL; keep the two in step. It opens the file it
	// draws (see GetImageFile) up to its last '.' followed by the part of the
	// name after the name's last '.', which for a name without '.' is a file
	// next to another folder. For an svg it uses the raster kept next to it,
	// <file up to '.'>texture.png, and when that is missing it reads the svg or
	// <file up to '.'>wmf / emf and writes the raster there.
	bool CanUseBrushTexture(CGraphicsAppImage* pAppImage, const std::wstring& sName)
	{
		if (!NSServerFileAccess::IsServer())
			return true;
		if (!pAppImage)
			return false;
		std::wstring sFolder = pAppImage->GetImagesDirectory();
		std::wstring sFile = GetImageFile(pAppImage, sName);
		std::wstring sBase = sFile.substr(0, sFile.rfind(L'.') + 1);
		std::wstring sExt = sName.substr(sName.rfind(L'.') + 1);

		if (!NSServerFileAccess::IsInsideFolder(sFolder, sFile) ||
			!NSServerFileAccess::IsInsideFolder(sFolder, sBase + sExt))
			return false;
		if (L"svg" != sExt)
			return true;
		return NSServerFileAccess::IsInsideFolder(sFolder, sBase + L"wmf") &&
			NSServerFileAccess::IsInsideFolder(sFolder, sBase + L"emf") &&
			NSServerFileAccess::IsWriteTargetInsideFolder(sFolder, sBase + L"texture.png");
	}

	// A file CGraphics writes into the images folder (texture.png, img.png).
	bool CanWriteImagesFile(CGraphicsAppImage* pAppImage, const std::wstring& sName)
	{
		if (!NSServerFileAccess::IsServer())
			return true;
		if (!pAppImage)
			return false;
		std::wstring sFolder = pAppImage->GetImagesDirectory();
		return NSServerFileAccess::IsWriteTargetInsideFolder(sFolder, sFolder + L"/" + sName);
	}
}

CGraphicsEmbed::CGraphicsEmbed() : m_pInternal(new NSGraphics::CGraphics())
{
}
CGraphicsEmbed::~CGraphicsEmbed()
{
	RELEASEOBJECT(m_pInternal);
}

CGraphicsAppImage* CGraphicsEmbed::GetAppImage()
{
	return m_pInternal->m_pAppImage;
}

void CGraphicsEmbed::SetAppImage(CGraphicsAppImage* appImage)
{
	m_pInternal->m_pAppImage = appImage;
}

namespace
{
	// The native object the host put into the global scope.
	bool IsHostNativeControl(CJSEmbedObject* pEmbedObject)
	{
		JSSmart<CJSContext> context = CJSContext::GetCurrent();
		if (!context.is_init())
			return false;
		JSSmart<CJSValue> native = context->GetGlobal()->get("native");
		return native.is_init() && native->isObject() && native->toObject()->getNative() == pEmbedObject;
	}
}

JSSmart<CJSValue> CGraphicsEmbed::create(JSSmart<CJSValue> Native, JSSmart<CJSValue> width_px, JSSmart<CJSValue> height_px, JSSmart<CJSValue> width_mm, JSSmart<CJSValue> height_mm)
{
	if (!Native->isNull())
	{
		JSSmart<CJSObject> pNativeObject = Native->toObject();
		CJSEmbedObject* pNativeEmbedObject = pNativeObject->getNative();

		if (m_pInternal->m_pAppImage && pNativeEmbedObject)
		{
			delete m_pInternal->m_pAppImage;
			m_pInternal->m_pAppImage = nullptr;
		}

		if (nullptr == m_pInternal->m_pAppImage)
			m_pInternal->m_pAppImage = new CGraphicsAppImage();

		if (pNativeEmbedObject)
		{
			// Only a native control names folders. On a server only the host's
			// one does: a script cannot set the folders of one it makes, and it
			// gets no folders here.
			CNativeControlEmbed* pNativeControl = dynamic_cast<CNativeControlEmbed*>(pNativeEmbedObject);
			if (pNativeControl && NSServerFileAccess::IsServer() && !IsHostNativeControl(pNativeEmbedObject))
				pNativeControl = NULL;
			if (pNativeControl)
			{
				NSNativeControl::CNativeControl* pControl = pNativeControl->m_pInternal;
				m_pInternal->m_pAppImage->SetFontsDirectory(pControl->m_strFontsDirectory);
				m_pInternal->m_pAppImage->SetImagesDirectory(pControl->m_strImagesDirectory);
			}
		}
		else if (!NSServerFileAccess::IsServer())
		{
			// Folders named by the script. On a server the folders come only
			// from the native object the host set up.
			JSSmart<CJSValue> checkResources = pNativeObject->get("isResourcesObject");
			if (checkResources->isBool() && checkResources->toBool())
			{
				m_pInternal->m_pAppImage->SetFontsDirectory(pNativeObject->get("fontsDirectory")->toStringW());
				m_pInternal->m_pAppImage->SetImagesDirectory(pNativeObject->get("imagesDirectory")->toStringW());
			}
		}
	}

	m_pInternal->init(width_px->toDouble(), height_px->toDouble(), width_mm->toDouble(), height_mm->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::Destroy()
{
	// For save image bits, if needed.
	m_pInternal->Destroy();
	RELEASEOBJECT(m_pInternal);
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::EndDraw()
{
	m_pInternal->EndDraw();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::put_GlobalAlpha(JSSmart<CJSValue> enable, JSSmart<CJSValue> globalAlpha)
{
	m_pInternal->put_GlobalAlpha(enable->toBool(), globalAlpha->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::Start_GlobalAlpha()
{
	m_pInternal->Start_GlobalAlpha();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::End_GlobalAlpha()
{
	m_pInternal->End_GlobalAlpha();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::p_color(JSSmart<CJSValue> r, JSSmart<CJSValue> g, JSSmart<CJSValue> b, JSSmart<CJSValue> a)
{
	m_pInternal->p_color(r->toInt32(), g->toInt32(), b->toInt32(), a->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::p_width(JSSmart<CJSValue> w)
{
	m_pInternal->p_width(w->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::p_dash(JSSmart<CJSValue> params)
{
	JSSmart<CJSArray> items = params->toArray();
	size_t length = items->getCount();
	double* dash = nullptr;
	if(length > 0)
		dash = new double[length];
	for(size_t i = 0; i < length; i++)
		dash[i] = items->get(i)->toDouble();
	m_pInternal->p_dash(length, dash);
	RELEASEARRAYOBJECTS(dash);
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::b_color1(JSSmart<CJSValue> r, JSSmart<CJSValue> g, JSSmart<CJSValue> b, JSSmart<CJSValue> a)
{
	m_pInternal->b_color1(r->toInt32(), g->toInt32(), b->toInt32(), a->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::b_color2(JSSmart<CJSValue> r, JSSmart<CJSValue> g, JSSmart<CJSValue> b, JSSmart<CJSValue> a)
{
	m_pInternal->b_color2(r->toInt32(), g->toInt32(), b->toInt32(), a->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::transform(JSSmart<CJSValue> sx, JSSmart<CJSValue> shy, JSSmart<CJSValue> shx, JSSmart<CJSValue> sy, JSSmart<CJSValue> tx, JSSmart<CJSValue> ty)
{
	m_pInternal->transform(sx->toDouble(), shy->toDouble(), shx->toDouble(), sy->toDouble(), tx->toDouble(), ty->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::CalculateFullTransform(JSSmart<CJSValue>  /*isInvertNeed*/)
{
	m_pInternal->CalculateFullTransform();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::_s()
{
	m_pInternal->_s();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::_e()
{
	m_pInternal->_e();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::_z()
{
	m_pInternal->_z();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::_m (JSSmart<CJSValue> x,  JSSmart<CJSValue> y)
{
	m_pInternal->_m(x->toDouble(), y->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::_l (JSSmart<CJSValue> x,  JSSmart<CJSValue> y)
{
	m_pInternal->_l(x->toDouble(), y->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::_c (JSSmart<CJSValue> x1, JSSmart<CJSValue> y1, JSSmart<CJSValue> x2, JSSmart<CJSValue> y2, JSSmart<CJSValue> x3, JSSmart<CJSValue> y3)
{
	m_pInternal->_c(x1->toDouble(), y1->toDouble(), x2->toDouble(), y2->toDouble(), x3->toDouble(), y3->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::_c2(JSSmart<CJSValue> x1, JSSmart<CJSValue> y1, JSSmart<CJSValue> x2, JSSmart<CJSValue> y2)
{
	m_pInternal->_c2(x1->toDouble(), y1->toDouble(), x2->toDouble(), y2->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::ds()
{
	m_pInternal->ds();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::df()
{
	m_pInternal->df();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::save()
{
	if (!CanWriteImagesFile(m_pInternal->m_pAppImage, L"img.png"))
		return NULL;
	m_pInternal->save();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::restore()
{
	m_pInternal->restore();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::clip()
{
	m_pInternal->clip();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::reset()
{
	m_pInternal->reset();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::FreeFont()
{
	m_pInternal->FreeFont();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::ClearLastFont()
{
	m_pInternal->ClearLastFont();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawImage2(JSSmart<CJSValue> img, JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h, JSSmart<CJSValue> alpha, JSSmart<CJSValue>  /*srcRect*/)
{
	std::wstring sUrl = img->toStringW();
	if (m_pInternal->m_pAppImage && m_pInternal->m_pAppImage->m_internal->IsNeedDownload(sUrl))
	{
		// After a failed download CGraphics looks for the name itself, so
		// only the file a download was saved to goes unchecked.
		std::wstring sFile = m_pInternal->m_pAppImage->m_internal->GetImagePath(sUrl);
		if (!m_pInternal->m_pAppImage->m_internal->IsDownloadedFile(sUrl, sFile) && !CanReadImage(m_pInternal->m_pAppImage, sUrl))
			return NULL;
		sUrl = sFile;
	}
	else if (!CanReadImage(m_pInternal->m_pAppImage, sUrl))
		return NULL;

	m_pInternal->drawImage(sUrl, x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble(), alpha->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawImage (JSSmart<CJSValue> img, JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h, JSSmart<CJSValue> alpha, JSSmart<CJSValue>  /*srcRect*/, JSSmart<CJSValue>  /*nativeImage*/)
{
	std::wstring sUrl = img->toStringW();
	if (m_pInternal->m_pAppImage && m_pInternal->m_pAppImage->m_internal->IsNeedDownload(sUrl))
		sUrl = m_pInternal->m_pAppImage->m_internal->GetImagePath(sUrl);

	// CGraphics gets the name as the script passed it, also for a URL, so
	// that name is checked.
	if (!CanReadImage(m_pInternal->m_pAppImage, img->toStringW()))
		return NULL;

	m_pInternal->drawImage(img->toStringW(), x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble(), alpha->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::GetFont()
{
	return CJSContext::createString(m_pInternal->GetFont());
}
JSSmart<CJSValue> CGraphicsEmbed::font(JSSmart<CJSValue>  /*font_id*/, JSSmart<CJSValue>  /*font_size*/)
{
	m_pInternal->font();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::SetFont(JSSmart<CJSValue> path, JSSmart<CJSValue> face, JSSmart<CJSValue> size, JSSmart<CJSValue> style)
{
	m_pInternal->SetFont(path->toStringW(), face->toInt32(), size->toDouble(), style->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::GetTextPr()
{
	m_pInternal->GetTextPr();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::FillText(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> text)
{
	m_pInternal->FillText(x->toDouble(), y->toDouble(), text->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::t(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> _arr)
{
	m_pInternal->t(x->toDouble(), y->toDouble(), _arr->toStringW());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::FillText2(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> text, JSSmart<CJSValue>  /*cropX*/, JSSmart<CJSValue>  /*cropW*/)
{
	m_pInternal->FillText(x->toDouble(), y->toDouble(), text->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::t2(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> _arr, JSSmart<CJSValue>  /*cropX*/, JSSmart<CJSValue>  /*cropW*/)
{
	m_pInternal->t(x->toDouble(), y->toDouble(), _arr->toStringW());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::FillTextCode(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> lUnicode)
{
	m_pInternal->FillText(x->toDouble(), y->toDouble(), lUnicode->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::tg(JSSmart<CJSValue> text, JSSmart<CJSValue> x, JSSmart<CJSValue> y)
{
	m_pInternal->tg(text->toInt32(), x->toDouble(), y->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::charspace(JSSmart<CJSValue>  /*space*/)
{
	m_pInternal->charspace();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::private_FillGlyph (JSSmart<CJSValue>  /*pGlyph*/, JSSmart<CJSValue>  /*_bounds*/)
{
	m_pInternal->private_FillGlyph();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::private_FillGlyphC(JSSmart<CJSValue>  /*pGlyph*/, JSSmart<CJSValue>  /*cropX*/, JSSmart<CJSValue>  /*cropW*/)
{
	m_pInternal->private_FillGlyphC();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::private_FillGlyph2(JSSmart<CJSValue>  /*pGlyph*/)
{
	m_pInternal->private_FillGlyph2();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::SetIntegerGrid(JSSmart<CJSValue> param)
{
	m_pInternal->SetIntegerGrid(param->toBool());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::GetIntegerGrid()
{
	return CJSContext::createBool(m_pInternal->GetIntegerGrid());
}
JSSmart<CJSValue> CGraphicsEmbed::DrawStringASCII (JSSmart<CJSValue> text, JSSmart<CJSValue> x, JSSmart<CJSValue> y)
{
	m_pInternal->DrawStringASCII(text->toStringW(), x->toDouble(), y->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawStringASCII2(JSSmart<CJSValue> text, JSSmart<CJSValue> x, JSSmart<CJSValue> y)
{
	m_pInternal->DrawStringASCII(text->toStringW(), x->toDouble(), y->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawHeaderEdit(JSSmart<CJSValue> yPos, JSSmart<CJSValue>  /*lock_type*/, JSSmart<CJSValue>  /*sectionNum*/, JSSmart<CJSValue>  /*bIsRepeat*/, JSSmart<CJSValue>  /*type*/)
{
	m_pInternal->DrawHeaderEdit(yPos->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawFooterEdit(JSSmart<CJSValue> yPos, JSSmart<CJSValue>  /*lock_type*/, JSSmart<CJSValue>  /*sectionNum*/, JSSmart<CJSValue>  /*bIsRepeat*/, JSSmart<CJSValue>  /*type*/)
{
	m_pInternal->DrawFooterEdit(yPos->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawLockParagraph (JSSmart<CJSValue> x, JSSmart<CJSValue> y1, JSSmart<CJSValue> y2)
{
	m_pInternal->DrawLockParagraph(x->toDouble(), y1->toDouble(), y2->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawLockObjectRect(JSSmart<CJSValue> x, JSSmart<CJSValue> y,  JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->DrawLockObjectRect(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawEmptyTableLine(JSSmart<CJSValue> x1, JSSmart<CJSValue> y1, JSSmart<CJSValue> x2, JSSmart<CJSValue> y2)
{
	m_pInternal->DrawEmptyTableLine(x1->toDouble(), y1->toDouble(), x2->toDouble(), y2->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawSpellingLine  (JSSmart<CJSValue> y0, JSSmart<CJSValue> x0, JSSmart<CJSValue> x1, JSSmart<CJSValue> w)
{
	m_pInternal->DrawSpellingLine(y0->toDouble(), x0->toDouble(), x1->toDouble(), w->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawHorLine (JSSmart<CJSValue> align, JSSmart<CJSValue> y, JSSmart<CJSValue> x, JSSmart<CJSValue> r, JSSmart<CJSValue> penW)
{
	m_pInternal->drawHorLine(align->toInt32(), y->toDouble(), x->toDouble(), r->toDouble(), penW->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawHorLine2(JSSmart<CJSValue> align, JSSmart<CJSValue> y, JSSmart<CJSValue> x, JSSmart<CJSValue> r, JSSmart<CJSValue> penW)
{
	m_pInternal->drawHorLine2(align->toInt32(), y->toDouble(), x->toDouble(), r->toDouble(), penW->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawVerLine (JSSmart<CJSValue> align, JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> b, JSSmart<CJSValue> penW)
{
	m_pInternal->drawVerLine(align->toInt32(), x->toDouble(), y->toDouble(), b->toDouble(), penW->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawHorLineExt(JSSmart<CJSValue> align, JSSmart<CJSValue> y, JSSmart<CJSValue> x, JSSmart<CJSValue> r, JSSmart<CJSValue> penW, JSSmart<CJSValue> leftMW, JSSmart<CJSValue> rightMW)
{
	m_pInternal->drawHorLineExt(align->toInt32(), y->toDouble(), x->toDouble(), r->toDouble(), penW->toDouble(), leftMW->toDouble(), rightMW->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::rect     (JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->rect(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::TableRect(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->TableRect(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::AddClipRect(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->AddClipRect(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::RemoveClipRect()
{
	m_pInternal->RemoveClipRect();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::SetClip(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->SetClip(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::RemoveClip()
{
	m_pInternal->restore();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawMailMergeField(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->drawMailMergeField(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawSearchResult  (JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->drawSearchResult(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::drawFlowAnchor    (JSSmart<CJSValue>  /*x*/, JSSmart<CJSValue>  /*y*/)
{
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::SavePen()
{
	m_pInternal->SavePen();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::RestorePen()
{
	m_pInternal->RestorePen();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::SaveBrush()
{
	m_pInternal->SaveBrush();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::RestoreBrush()
{
	m_pInternal->RestoreBrush();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::SavePenBrush()
{
	m_pInternal->SavePenBrush();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::RestorePenBrush()
{
	m_pInternal->RestorePenBrush();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::SaveGrState()
{
	m_pInternal->SaveGrState();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::RestoreGrState()
{
	m_pInternal->RestoreGrState();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::StartClipPath()
{
	m_pInternal->StartClipPath();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::EndClipPath()
{
	m_pInternal->EndClipPath();
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::StartCheckTableDraw()
{
	return CJSContext::createBool(m_pInternal->StartCheckTableDraw());
}
JSSmart<CJSValue> CGraphicsEmbed::SetTextClipRect(JSSmart<CJSValue> _l, JSSmart<CJSValue> _t, JSSmart<CJSValue> _r, JSSmart<CJSValue> _b)
{
	m_pInternal->SetTextClipRect(_l->toDouble(), _t->toDouble(), _r->toDouble(), _b->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::AddSmartRect   (JSSmart<CJSValue> x,  JSSmart<CJSValue> y,  JSSmart<CJSValue> w,  JSSmart<CJSValue> h, JSSmart<CJSValue>  /*pen_w*/)
{
	m_pInternal->rect(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::CheckUseFonts2 (JSSmart<CJSValue>  /*_transform*/)
{
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::UncheckUseFonts2()
{
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::Drawing_StartCheckBounds(JSSmart<CJSValue>  /*x*/, JSSmart<CJSValue>  /*y*/, JSSmart<CJSValue>  /*w*/, JSSmart<CJSValue>  /*h*/)
{
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::Drawing_EndCheckBounds()
{
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawPresentationComment(JSSmart<CJSValue>  /*type*/, JSSmart<CJSValue>  /*x*/, JSSmart<CJSValue>  /*y*/, JSSmart<CJSValue>  /*w*/, JSSmart<CJSValue>  /*h*/)
{
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawPolygon(JSSmart<CJSValue>  /*oPath*/, JSSmart<CJSValue>  /*lineWidth*/, JSSmart<CJSValue>  /*shift*/)
{
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::DrawFootnoteRect(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->DrawFootnoteRect(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::toDataURL(JSSmart<CJSValue> type)
{
	return CJSContext::createString(m_pInternal->toDataURL(type->toStringW()));
}
JSSmart<CJSValue> CGraphicsEmbed::GetPenColor()
{
	JSSmart<CJSObject> e = CJSContext::createObject();
	NSGraphics::CColor res = m_pInternal->GetPenColor();
	e->set("R", res.r);
	e->set("G", res.g);
	e->set("B", res.b);
	e->set("A", res.a);
	return e->toValue();
}
JSSmart<CJSValue> CGraphicsEmbed::GetBrushColor()
{
	JSSmart<CJSObject> e = CJSContext::createObject();
	NSGraphics::CColor res = m_pInternal->GetBrushColor();
	e->set("R", res.r);
	e->set("G", res.g);
	e->set("B", res.b);
	e->set("A", res.a);
	return e->toValue();
}
JSSmart<CJSValue> CGraphicsEmbed::put_brushTexture(JSSmart<CJSValue> src, JSSmart<CJSValue> type)
{
	std::wstring sUrl = src->toStringW();
	if (m_pInternal->m_pAppImage && m_pInternal->m_pAppImage->m_internal->IsNeedDownload(sUrl))
	{
		// After a failed download CGraphics looks for the name itself, so
		// only the file a download was saved to goes unchecked.
		std::wstring sFile = m_pInternal->m_pAppImage->m_internal->GetImagePath(sUrl);
		if (!m_pInternal->m_pAppImage->m_internal->IsDownloadedFile(sUrl, sFile) && !CanUseBrushTexture(m_pInternal->m_pAppImage, sUrl))
			return NULL;
		sUrl = sFile;
	}
	else if (0 == sUrl.find(L"data:"))
	{
		// decoded into texture.png of the images folder
		if (!CanWriteImagesFile(m_pInternal->m_pAppImage, L"texture.png"))
			return NULL;
	}
	else if (!CanUseBrushTexture(m_pInternal->m_pAppImage, sUrl))
		return NULL;

	m_pInternal->put_brushTexture(sUrl, type->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::put_brushTextureMode(JSSmart<CJSValue> mode)
{
	m_pInternal->put_brushTextureMode(mode->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::put_BrushTextureAlpha(JSSmart<CJSValue> a)
{
	m_pInternal->put_BrushTextureAlpha(a->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::put_BrushGradient(JSSmart<CJSValue> colors, JSSmart<CJSValue> transparent, JSSmart<CJSValue> x0, JSSmart<CJSValue> y0, JSSmart<CJSValue> x1, JSSmart<CJSValue> y1, JSSmart<CJSValue> r0, JSSmart<CJSValue> r1)
{
	JSSmart<CJSArray> items = colors->toArray();
	size_t length = items->getCount() / 5;
	LONG* color = nullptr;
	double* pos = nullptr;
	if (length > 0)
	{
		color = new LONG[length];
		pos = new double[length];

		LONG R, G, B, A;
		for (size_t i = 0; i < 5 * length; i++)
		{
			JSSmart<CJSValue> item = items->get(i);
			size_t nDel = i % 5;
			switch (nDel)
			{
			case 0: pos[i / 5] = item->toDouble() / 100000.0; break;
			case 1: R = item->toInt32(); break;
			case 2: G = item->toInt32(); break;
			case 3: B = item->toInt32(); break;
			case 4:
				A = item->toInt32();
				if (!transparent->isNull())
					A = transparent->toInt32();
				color[i / 5] = R | (G << 8) | (B << 16) | (A << 24);
				break;
			default:
				break;
			}
		}
	}

	double _x0 = x0->toDouble() / 100000.0;
	double _y0 = y0->toDouble() / 100000.0;
	double _x1 = x1->toDouble() / 100000.0;
	double _y1 = y1->toDouble() / 100000.0;
	double _r0 = r0->toDouble() / 100000.0;
	double _r1 = r1->toDouble() / 100000.0;

	m_pInternal->put_BrushGradient(color, pos, length, _x0, _y0, _x1, _y1, _r0, _r1);

	RELEASEARRAYOBJECTS(color);
	RELEASEARRAYOBJECTS(pos);
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::TransformPointX(JSSmart<CJSValue> x, JSSmart<CJSValue> y)
{
	return CJSContext::createDouble(m_pInternal->TransformPointX(x->toDouble(), y->toDouble()));
}
JSSmart<CJSValue> CGraphicsEmbed::TransformPointY(JSSmart<CJSValue> x, JSSmart<CJSValue> y)
{
	return CJSContext::createDouble(m_pInternal->TransformPointY(x->toDouble(), y->toDouble()));
}
JSSmart<CJSValue> CGraphicsEmbed::put_LineJoin(JSSmart<CJSValue> join)
{
	m_pInternal->put_LineJoin(join->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::get_LineJoin()
{
	return CJSContext::createInt(m_pInternal->GetLineJoin());
}
JSSmart<CJSValue> CGraphicsEmbed::put_TextureBounds(JSSmart<CJSValue> x, JSSmart<CJSValue> y, JSSmart<CJSValue> w, JSSmart<CJSValue> h)
{
	m_pInternal->put_TextureBounds(x->toDouble(), y->toDouble(), w->toDouble(), h->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::GetlineWidth()
{
	return CJSContext::createDouble(m_pInternal->GetlineWidth());
}
JSSmart<CJSValue> CGraphicsEmbed::DrawPath(JSSmart<CJSValue> path)
{
	m_pInternal->DrawPath(path->toInt32());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::CoordTransformOffset(JSSmart<CJSValue> tx, JSSmart<CJSValue> ty)
{
	m_pInternal->CoordTransformOffset(tx->toDouble(), ty->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::GetTransform()
{
	JSSmart<CJSObject> e = CJSContext::createObject();
	NSGraphics::CTransform res = m_pInternal->GetTransform();
	e->set("sx",  res.sx);
	e->set("shx", res.shx);
	e->set("shy", res.shy);
	e->set("sy",  res.sy);
	e->set("tx",  res.tx);
	e->set("ty",  res.ty);
	return e->toValue();
}

JSSmart<CJSValue> CGraphicsEmbed::CreateLayer(JSSmart<CJSValue> opacity)
{
	m_pInternal->CreateLayer(opacity->toDouble());
	return nullptr;
}
JSSmart<CJSValue> CGraphicsEmbed::BlendLayer()
{
	m_pInternal->BlendLayer();
	return nullptr;
}
