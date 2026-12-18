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
			return NULL;
		BYTE* pMem = new BYTE[Len];
		if (!pMem)
			return NULL;

		memcpy(pMem, Data, Len);
		return pMem;
	}

	CJSDataBuffer::CJSDataBuffer()
	{
		Data = NULL;
		Len = 0;
		IsExternalize = false;
	}

	void CJSDataBuffer::Free()
	{
		if (Data)
		{
			NSAllocator::Free(Data, Len);
			Data = NULL;
		}
	}

	CJSTypedArray::CJSTypedArray(BYTE* data, int count)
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
