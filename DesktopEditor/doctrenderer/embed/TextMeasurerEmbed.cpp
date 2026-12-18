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

#include "./TextMeasurerEmbed.h"
#include "./PointerEmbed.h"
#include "./../../fontengine/TextShaper.h"
#include "./../../fontengine/TextHyphen.h"

// The pointer object a script passed, or nullptr when it gave something else
// or freed it with FreeEmbedObject. Methods that get nullptr do nothing.
static CPointerEmbedObject* GetPointerObject(JSSmart<CJSValue> value)
{
	if (!value.is_init() || !value->isObject())
		return nullptr;
	return dynamic_cast<CPointerEmbedObject*>(value->toObject()->getNative());
}
static void* GetPointerData(JSSmart<CJSValue> value)
{
	CPointerEmbedObject* pObject = GetPointerObject(value);
	return pObject ? pObject->Data : nullptr;
}

#define RAW_POINTER(value) GetPointerData(value)
#define POINTER_OBJECT(value) GetPointerObject(value)

// In JS we don't want each face to own a library reference and force all faces
// to be deleted before the library, so we keep our own reference counter.
// That is, use FT_Library_Reference/FT_Library_UnReference.


class CExternalPointerJS : public NSShaper::CExternalPointer
{
public:
	CExternalPointerJS() : NSShaper::CExternalPointer() {}
	virtual ~CExternalPointerJS() {}

public:
	virtual void Alloc(const unsigned int& len)
	{
		Len = len;
		Data = NSAllocator::Alloc((size_t)Len);
	}
	virtual void Free()
	{
		if (Data)
			NSAllocator::Free(Data, (size_t)Len);
	}
};

CTextMeasurerEmbed::CTextMeasurerEmbed()
{
	m_hyphen_engine = new NSHyphen::CEngine();
}
CTextMeasurerEmbed::~CTextMeasurerEmbed()
{
	NSHyphen::CEngine* tmp = (NSHyphen::CEngine*)m_hyphen_engine;
	delete tmp;
	m_hyphen_engine = nullptr;
}

JSSmart<CJSValue> CTextMeasurerEmbed::FT_Malloc(JSSmart<CJSValue> typed_array_or_len)
{
	void* pData = nullptr;
	size_t len = 0;

	if (typed_array_or_len->isNumber())
	{
		len = (size_t)typed_array_or_len->toInt32();
		if (0 != len)
			pData = malloc(len);
	}
	else
	{
		JSSmart<CJSTypedArray> typedArray = typed_array_or_len->toTypedArray();
		CJSDataBuffer pBuffer = typedArray->getData();
		pData = malloc(pBuffer.Len);
		memcpy(pData, pBuffer.Data, pBuffer.Len);
		if (pBuffer.IsExternalize)
			pBuffer.Free();
	}

	CPointerEmbedObject* pObject = new CPointerEmbedObject(pData, NSPointerObjectDeleters::FreeDeleter);
	return pObject->createObject();
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_Free(JSSmart<CJSValue> pointer)
{
	CPointerEmbedObject* pEmbed = POINTER_OBJECT(pointer);
	if (pEmbed)
		pEmbed->Free();
	return CJSContext::createUndefined();
}

JSSmart<CJSValue> CTextMeasurerEmbed::FT_Init()
{
	CPointerEmbedObject* pointer = new CPointerEmbedObject(NSShaper::FT_Library_Init(), [](void* data) { NSShaper::FT_Library_UnReference(data); });
	return pointer->createObject();
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_Set_TrueType_HintProp(JSSmart<CJSValue> library, JSSmart<CJSValue> tt_interpreter)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	unsigned int nInterpreter = tt_interpreter->toUInt32();
	void* ftlibrary = RAW_POINTER(library);
	if (!ftlibrary)
		return CJSContext::createInt(-1);
	return CJSContext::createInt(NSShaper::FT_Set_TrueType_HintProp(ftlibrary, nInterpreter));
}

JSSmart<CJSValue> CTextMeasurerEmbed::FT_Open_Face(JSSmart<CJSValue> library, JSSmart<CJSValue> memory, JSSmart<CJSValue> size, JSSmart<CJSValue> face_index)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	unsigned int nSize = size->toUInt32();
	int nFaceIndex = face_index->toInt32();
	void* ftlibrary = RAW_POINTER(library);
	void* pMemory = RAW_POINTER(memory);
	if (!ftlibrary || !pMemory)
		return CJSContext::createNull();
	void* face = NSShaper::FT_Open_Face(ftlibrary, (unsigned char*)pMemory, nSize, nFaceIndex);
	if (nullptr != face)
		NSShaper::FT_Library_Reference(ftlibrary);
	CPointerEmbedObject* pointer = new CPointerEmbedObject(face, [](void* data) { NSShaper::FT_Done_Face_With_Library(data); });
	return pointer->createObject();
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_Open_Face2(JSSmart<CJSValue> library, JSSmart<CJSValue> array, JSSmart<CJSValue> face_index)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	int nFaceIndex = face_index->toInt32();
	JSSmart<CJSTypedArray> typedArray = array->toTypedArray();
	CJSDataBuffer buffer = typedArray->getData();
	void* ftlibrary = RAW_POINTER(library);
	if (!ftlibrary)
		return CJSContext::createNull();
	void* face = NSShaper::FT_Open_Face(ftlibrary, (unsigned char*)buffer.Data, (unsigned int)buffer.Len, nFaceIndex);
	if (nullptr != face)
		NSShaper::FT_Library_Reference(ftlibrary);
	CPointerEmbedObject* pointer = new CPointerEmbedObject(face, [](void* data) { NSShaper::FT_Done_Face_With_Library(data); });
	return pointer->createObject();
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_GetFaceInfo(JSSmart<CJSValue> face)
{
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createNull();
	CExternalPointerJS result;
	if (!NSShaper::FT_GetFaceInfo(pFace, &result))
		return CJSContext::createNull();

	return CJSContext::createUint8Array(result.Data, result.Len, false);
}

JSSmart<CJSValue> CTextMeasurerEmbed::FT_Load_Glyph(JSSmart<CJSValue> face, JSSmart<CJSValue> gid, JSSmart<CJSValue> mode)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	unsigned int nGid = gid->toUInt32();
	int nMode = mode->toInt32();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createInt(-1);
	return CJSContext::createInt(NSShaper::FT_Load_Glyph(pFace, nGid, nMode));
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_Get_Glyph_Measure_Params(JSSmart<CJSValue> face, JSSmart<CJSValue> is_vector)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	bool bIsVector = is_vector->toBool();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createNull();
	CExternalPointerJS result;
	if (!NSShaper::FT_Get_Glyph_Measure_Params(pFace, bIsVector, &result))
		return CJSContext::createNull();

	return CJSContext::createUint8Array(result.Data, result.Len, false);
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_Get_Glyph_Render_Params(JSSmart<CJSValue> face, JSSmart<CJSValue> render_mode)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	int nRenderMode = render_mode->toInt32();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createNull();
	CExternalPointerJS result;
	if (!NSShaper::FT_Get_Glyph_Render_Params(pFace, nRenderMode, &result))
		return CJSContext::createNull();

	return CJSContext::createUint8Array(result.Data, result.Len, false);
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_Get_Glyph_Render_Buffer(JSSmart<CJSValue> face, JSSmart<CJSValue> size)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	int nSize = size->toInt32();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createNull();

	void* Data = NSShaper::FT_Get_Glyph_Render_Buffer(pFace);
	int nSizeMax = NSShaper::FT_Get_Glyph_Render_BufferSize(pFace);
	if (nSize > nSizeMax)
		nSize = nSizeMax;
	if (nSize <= 0 || !Data)
		return CJSContext::createUint8Array(nullptr, 0, false);

	// A copy: the buffer belongs to the face and changes or goes away with
	// the next glyph or when the face is freed.
	BYTE* pCopy = NSAllocator::Alloc((size_t)nSize);
	memcpy(pCopy, Data, (size_t)nSize);
	return CJSContext::createUint8Array(pCopy, nSize, false);
}

JSSmart<CJSValue> CTextMeasurerEmbed::FT_Set_Transform(JSSmart<CJSValue> face, JSSmart<CJSValue> xx, JSSmart<CJSValue> yx, JSSmart<CJSValue> xy, JSSmart<CJSValue> yy)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	int nXX = xx->toInt32(), nYX = yx->toInt32(), nXY = xy->toInt32(), nYY = yy->toInt32();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createUndefined();
	NSShaper::FT_Set_Transform(pFace, nXX, nYX, nXY, nYY);
	return CJSContext::createUndefined();
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_Set_Char_Size(JSSmart<CJSValue> face, JSSmart<CJSValue> char_width, JSSmart<CJSValue> char_height, JSSmart<CJSValue> hres, JSSmart<CJSValue> vres)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	int nCharWidth = char_width->toInt32(), nCharHeight = char_height->toInt32();
	unsigned int nHRes = hres->toUInt32(), nVRes = vres->toUInt32();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createInt(-1);
	return CJSContext::createInt(NSShaper::FT_Set_Char_Size(pFace, nCharWidth, nCharHeight, nHRes, nVRes));
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_SetCMapForCharCode(JSSmart<CJSValue> face, JSSmart<CJSValue> unicode)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	unsigned int nUnicode = unicode->toUInt32();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createUInt(0);
	return CJSContext::createUInt(NSShaper::FT_SetCMapForCharCode(pFace, nUnicode));
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_GetKerningX(JSSmart<CJSValue> face, JSSmart<CJSValue> gid1, JSSmart<CJSValue> gid2)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	unsigned int nGid1 = gid1->toUInt32(), nGid2 = gid2->toUInt32();
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createInt(0);
	return CJSContext::createInt(NSShaper::FT_GetKerningX(pFace, nGid1, nGid2));
}
JSSmart<CJSValue> CTextMeasurerEmbed::FT_GetFaceMaxAdvanceX(JSSmart<CJSValue> face)
{
	void* pFace = RAW_POINTER(face);
	if (!pFace)
		return CJSContext::createInt(0);
	return CJSContext::createInt(NSShaper::FT_GetFaceMaxAdvanceX(pFace));
}

#ifdef SUPPORT_HARFBUZZ_SHAPER
JSSmart<CJSValue> CTextMeasurerEmbed::HB_LanguageFromString(JSSmart<CJSValue> language_bcp_47)
{
	void* Data = NSShaper::HB_LanguageFromString(language_bcp_47->toStringA());
	CPointerEmbedObject* pObject = new CPointerEmbedObject(Data, NSPointerObjectDeleters::EmptyDeleter);
	return pObject->createObject();
}

JSSmart<CJSValue> CTextMeasurerEmbed::HB_ShapeText(JSSmart<CJSValue> face, JSSmart<CJSValue> font, JSSmart<CJSValue> text,
												   JSSmart<CJSValue> nFeatures, JSSmart<CJSValue> nScript, JSSmart<CJSValue> nDirection, JSSmart<CJSValue> nLanguage)
{
	// The other arguments first: their valueOf can run script code, which
	// may free the object the pointer belongs to.
	unsigned int nFeaturesValue = nFeatures->toUInt32();
	unsigned int nScriptValue = nScript->toUInt32();
	unsigned int nDirectionValue = nDirection->toUInt32();

	// The text up to its first 0 byte, but never past the end of the array.
	JSSmart<CJSTypedArray> typedArray = text->toTypedArray();
	CJSDataBuffer buffer = typedArray->getData();
	std::string sText;
	if (buffer.Data && buffer.Len > 0)
	{
		const char* pText = (const char*)buffer.Data;
		const void* pEnd = memchr(pText, 0, buffer.Len);
		sText.assign(pText, pEnd ? (size_t)((const char*)pEnd - pText) : buffer.Len);
	}
	if (buffer.IsExternalize)
		buffer.Free();

	CPointerEmbedObject* pFont = POINTER_OBJECT(font);
	void* pFace = RAW_POINTER(face);
	if (!pFont || !pFace)
		return CJSContext::createNull();

	CExternalPointerJS result;
	NSShaper::HB_ShapeText(pFace, pFont->Data, sText,
						   nFeaturesValue, nScriptValue, nDirectionValue, RAW_POINTER(nLanguage),
						   &result, true);

	if (nullptr == result.Data)
		return CJSContext::createNull();

	return CJSContext::createUint8Array(result.Data, result.Len, false);
}

JSSmart<CJSValue> CTextMeasurerEmbed::HB_FontMalloc()
{
	CPointerEmbedObject* pObject = new CPointerEmbedObject(nullptr, [](void* data) { NSShaper::HB_FontFree(data); });
	return pObject->createObject();
}

JSSmart<CJSValue> CTextMeasurerEmbed::HB_FontFree(JSSmart<CJSValue> font)
{
	CPointerEmbedObject* pFont = POINTER_OBJECT(font);
	if (pFont)
		pFont->Free();
	return CJSContext::createUndefined();
}
#endif

JSSmart<CJSValue> CTextMeasurerEmbed::Hyphen_SetCacheSize(JSSmart<CJSValue> size)
{
	((NSHyphen::CEngine*)m_hyphen_engine)->SetCacheSize(size->toInt32());
	return CJSContext::createUndefined();
}

inline int GetUtf8SymbolLen(const unsigned char& c)
{
	if (0x00 == (c & 0x80))
		return 1;
	else if (0x00 == (c & 0x20))
		return 2;
	else if (0x00 == (c & 0x10))
		return 3;
	else if (0x00 == (c & 0x0F) || 0x00 == (c & 0x08))
		return 4;
	else if (0x00 == (c & 0x04))
		return 5;
	return 6;
}

JSSmart<CJSValue> CTextMeasurerEmbed::Hyphen_Word(JSSmart<CJSValue> lang, JSSmart<CJSValue> word)
{
	std::string sWord = word->toStringA();
	const char* curUnicode = sWord.c_str();
	char* result = ((NSHyphen::CEngine*)m_hyphen_engine)->Process(lang->toInt32(), curUnicode, (int)sWord.length());

	if (!result)
		return CJSContext::createNull();

	int count = 0;
	int pos = 0;

	while (result[pos] != 0)
	{
		if (1 == (result[pos] & 1))
			++count;
		++pos;
	}

	if (0 == count)
		return CJSContext::createNull();

	CJSArray* ret = CJSContext::createArray(count);

	pos = 0;
	count = 0;
	while (result[pos] != 0)
	{
		if (1 == (result[pos] & 1))
			ret->set(count++, CJSContext::createInt(pos + 1));
		pos++;
	}

	return ret;
}

JSSmart<CJSValue> CTextMeasurerEmbed::Hyphen_IsDictionaryExist(JSSmart<CJSValue> lang)
{
	return CJSContext::createBool(((NSHyphen::CEngine*)m_hyphen_engine)->IsDictionaryExist(lang->toInt32()));
}
