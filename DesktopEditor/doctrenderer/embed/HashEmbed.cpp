#include "HashEmbed.h"

// The algorithm number comes from the script: only those CHash knows, as
// the digest length is looked up in a table with one entry per algorithm.
static bool IsKnownHashAlg(const int& nAlg)
{
	return nAlg >= CHash::haMD2 && nAlg <= CHash::haWHIRLPOOL;
}

JSSmart<CJSValue> CHashEmbed::hash(JSSmart<CJSValue> data, JSSmart<CJSValue> size, JSSmart<CJSValue> alg)
{
	std::string _data = data->toStringA();
	int _size = size->toInt32();
	int _alg = alg->toInt32();
	if (!IsKnownHashAlg(_alg))
		return CJSContext::createNull();
	// Hash only the bytes the string holds.
	if (_size < 0 || (size_t)_size > _data.length())
		_size = (int)_data.length();
	unsigned char* pData = m_pHash->hash(reinterpret_cast<const unsigned char*>(_data.c_str()), _size, _alg);
	return CJSContext::createUint8Array(pData, CHash::getDigestLength(static_cast<CHash::HashAlgs>(_alg)), false);
}

JSSmart<CJSValue> CHashEmbed::hash2(JSSmart<CJSValue> password, JSSmart<CJSValue> salt, JSSmart<CJSValue> spinCount, JSSmart<CJSValue> alg)
{
	std::string _password = password->toStringA();
	std::string _salt = salt->toStringA();
	int _spinCount = spinCount->toInt32();
	int _alg = alg->toInt32();
	if (!IsKnownHashAlg(_alg))
		return CJSContext::createNull();
	unsigned char* pData = m_pHash->hash2(reinterpret_cast<const char*>(_password.c_str()), reinterpret_cast<const char*>(_salt.c_str()), _spinCount, _alg);
	return CJSContext::createUint8Array(pData, CHash::getDigestLength(static_cast<CHash::HashAlgs>(_alg)), false);
}
