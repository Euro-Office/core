#include "MemoryStreamEmbed.h"

JSSmart<CJSValue> CMemoryStreamEmbed::Copy(JSSmart<CJSValue> stream, JSSmart<CJSValue> pos, JSSmart<CJSValue> len)
{
	// The source must be a memory stream, and pos and len, which come from
	// the script, must lie within what was written to it.
	JSSmart<CJSObject> _obj = stream->toObject();
	CMemoryStreamEmbed* pSource = dynamic_cast<CMemoryStreamEmbed*>(_obj->getNative());
	if (!pSource)
		return NULL;
	int nPos = pos->toInt32();
	int nLen = len->toInt32();
	int nSize = pSource->m_pInternal->GetSize();
	if (nPos < 0 || nLen < 0 || nPos > nSize || nLen > nSize - nPos)
		return NULL;
	m_pInternal->Copy(pSource->m_pInternal, (size_t)nPos, (size_t)nLen);
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::ClearNoAttack()
{
	m_pInternal->ClearNoAttack();
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteByte(JSSmart<CJSValue> value)
{
	m_pInternal->WriteBYTE((BYTE)value->toInt32());
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteBool(JSSmart<CJSValue> value)
{
	m_pInternal->WriteBYTE(value->toBool() ? 1 : 0);
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteLong(JSSmart<CJSValue> value)
{
	m_pInternal->WriteLONG((LONG)value->toInt32());
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteDouble(JSSmart<CJSValue> value)
{
	m_pInternal->WriteLONG((LONG)(value->toDouble() * 100000));
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteDouble2(JSSmart<CJSValue> value)
{
	m_pInternal->WriteDouble(value->toDouble());
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteStringA(JSSmart<CJSValue> value)
{
	std::string param = value->toStringA();
	m_pInternal->WriteStringA2(param.c_str(), (int)param.length());
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteString(JSSmart<CJSValue> value)
{
	std::wstring param = value->toStringW();
	m_pInternal->WriteString(param.c_str(), (int)param.length());
	return NULL;
}

JSSmart<CJSValue> CMemoryStreamEmbed::WriteString2(JSSmart<CJSValue> value)
{
	std::wstring param = value->toStringW();
	m_pInternal->WriteString2(param.c_str(), (int)param.length());
	return NULL;
}
