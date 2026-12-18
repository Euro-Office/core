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

#include "js_base.h"
#include "js_base_p.h"

namespace NSJSBase {

	CJSValue::CJSValue()
	{
	}

	CJSValue::~CJSValue()
	{
	}

	CJSEmbedObjectPrivateBase::CJSEmbedObjectPrivateBase()
	{
	}

	CJSEmbedObjectPrivateBase::~CJSEmbedObjectPrivateBase()
	{
	}

	CJSEmbedObjectAdapterBase::CJSEmbedObjectAdapterBase()
	{
	}

	CJSEmbedObjectAdapterBase::~CJSEmbedObjectAdapterBase()
	{
	}

	CJSEmbedObject::CJSEmbedObject()
	{
		embed_native_internal = nullptr;
		m_pAdapter = nullptr;
		m_isExternalize = false;
		m_isHostObject = false;
		m_isFreedByScript = false;
	}

	CJSEmbedObject::~CJSEmbedObject()
	{
		RELEASEOBJECT(embed_native_internal);
		RELEASEOBJECT(m_pAdapter);
	}

	void* CJSEmbedObject::getObject()
	{
		return nullptr;
	}

	void CJSEmbedObject::SetExternalize(const bool& isExternalize)
	{
		m_isExternalize = isExternalize;
	}

	bool CJSEmbedObject::GetExternalize()
	{
		return m_isExternalize;
	}

	bool CJSEmbedObject::IsHostObject()
	{
		return m_isHostObject;
	}

	void CJSEmbedObject::SetHostObject()
	{
		m_isHostObject = true;
	}

	bool CJSEmbedObject::IsFreedByScript()
	{
		return m_isFreedByScript;
	}

	void CJSEmbedObject::SetFreedByScript()
	{
		m_isFreedByScript = true;
	}

	CJSEmbedObjectAdapterBase* CJSEmbedObject::getAdapter()
	{
		return nullptr;
	}

	void CJSContext::AddEmbedCreator(const std::string& name,
									 EmbedObjectCreator creator,
									 const bool& isAllowedInJS)
	{
		CEmbedObjectRegistrator& oRegistrator = CEmbedObjectRegistrator::getInstance();
		oRegistrator.Register(name, creator, isAllowedInJS);
	}

	CJSObject::CJSObject()
	{
	}

	CJSObject::~CJSObject()
	{
	}

	void CJSObject::set(const char* name, JSSmart<CJSObject> obj)
	{
		this->set(name, obj->toValue());
	}

	CJSArray::CJSArray()
	{
	}

	CJSArray::~CJSArray()
	{
	}

	BYTE* CJSDataBuffer::Copy()
	{
		if (0 == Len)
			return nullptr;
		BYTE* pMem = new BYTE[Len];
		if (!pMem)
			return nullptr;

		memcpy(pMem, Data, Len);
		return pMem;
	}

	CJSDataBuffer::CJSDataBuffer()
	{
		Data = nullptr;
		Len = 0;
		IsExternalize = false;
	}

	void CJSDataBuffer::Free()
	{
		if (Data)
		{
			NSAllocator::Free(Data, Len);
			Data = nullptr;
		}
	}

	CJSTypedArray::CJSTypedArray(BYTE*  /*data*/, int  /*count*/)
	{
	}

	CJSTypedArray::~CJSTypedArray()
	{
	}

	CJSFunction::CJSFunction()
	{
	}

	CJSFunction::~CJSFunction()
	{
	}

	CJSTryCatch::CJSTryCatch()
	{
	}

	CJSTryCatch::~CJSTryCatch()
	{
	}

	CJSValue* CJSContext::createUint8Array(const std::wstring& sFilePath)
	{
		NSFile::CFileBinary oFileBinary;
		if (oFileBinary.OpenFile(sFilePath))
		{
			long nFileSize = oFileBinary.GetFileSize();
			BYTE* pData = NSAllocator::Alloc((size_t)nFileSize);
			DWORD dwSizeRead;
			if (oFileBinary.ReadFile(pData, (DWORD)nFileSize, dwSizeRead))
			{
				return CJSContext::createUint8Array(pData, (int)nFileSize, false);
			}
			NSAllocator::Free(pData, (size_t)nFileSize);
		}
		return CJSContext::createNull();
	}

	JSSmart<CJSObject> CJSContext::createEmbedObject(const std::string& name)
	{
		// Made by the engine directly, not through CreateEmbedObject() in the
		// global scope, which a script may have replaced.
		return CreateEmbedObjectForHost(name);
	}

	CJSContextScope::CJSContextScope(JSSmart<CJSContext> context) : m_context(context)
	{
		m_context->Enter();
	}

	CJSContextScope::~CJSContextScope()
	{
		m_context->Exit();
	}
}
