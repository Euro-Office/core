/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#include "pdf_reader.h"

#include <zlib.h>

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace
{
	using PdfTest::CPdfValue;

	// Splits PDF syntax, objects or a content stream, into tokens
	class CPdfLexer
	{
	public:
		explicit CPdfLexer(const std::string& sData) : m_sData(sData), m_nPos(0) {}

		size_t Pos() const { return m_nPos; }
		void SetPos(size_t nPos) { m_nPos = nPos; }

		// Empty at the end of the data
		std::string Next()
		{
			const std::string& s = m_sData;
			size_t& i = m_nPos;
			while (i < s.size() && (IsSpace(s[i]) || '%' == s[i]))
			{
				if ('%' == s[i])
					while (i < s.size() && '\n' != s[i] && '\r' != s[i])
						++i;
				else
					++i;
			}
			if (i >= s.size())
				return "";

			const size_t nStart = i;
			const char c = s[i];
			if (('<' == c || '>' == c) && i + 1 < s.size() && c == s[i + 1])
				i += 2;
			else if ('[' == c || ']' == c || '{' == c || '}' == c)
				++i;
			else if ('(' == c)
			{
				for (int nDepth = 0; i < s.size(); ++i)
				{
					if ('\\' == s[i])
						++i;
					else if ('(' == s[i])
						++nDepth;
					else if (')' == s[i] && 0 == --nDepth)
					{
						++i;
						break;
					}
				}
			}
			else if ('<' == c)
			{
				i = s.find('>', i);
				i = (std::string::npos == i) ? s.size() : i + 1;
			}
			else
			{
				++i; // a name keeps its '/'
				while (i < s.size() && !IsSpace(s[i]) && !IsDelimiter(s[i]))
					++i;
			}
			return s.substr(nStart, i - nStart);
		}

		static bool IsNumber(const std::string& s)
		{
			return !s.empty() && (isdigit((unsigned char)s[0]) || '-' == s[0] || '+' == s[0] || '.' == s[0]);
		}
		// In a content stream: anything that is not an operand
		static bool IsOperator(const std::string& s)
		{
			return !s.empty() && !IsNumber(s) && std::string("/([]<").find(s[0]) == std::string::npos;
		}

	private:
		static bool IsSpace(char c) { return ' ' == c || '\n' == c || '\r' == c || '\t' == c || '\f' == c || '\0' == c; }
		static bool IsDelimiter(char c) { return std::string("()<>[]{}/%").find(c) != std::string::npos; }

		const std::string& m_sData;
		size_t m_nPos;
	};

	CPdfValue ParseValue(CPdfLexer& oLexer)
	{
		CPdfValue oValue;
		const std::string sToken = oLexer.Next();
		if ("<<" == sToken)
		{
			oValue.eType = CPdfValue::Dict;
			for (std::string sKey = oLexer.Next(); !sKey.empty() && ">>" != sKey; sKey = oLexer.Next())
				oValue.mDict[sKey] = ParseValue(oLexer);
		}
		else if ("[" == sToken)
		{
			oValue.eType = CPdfValue::Array;
			while (true)
			{
				const size_t nPos = oLexer.Pos();
				const std::string sNext = oLexer.Next();
				if (sNext.empty() || "]" == sNext)
					break;
				oLexer.SetPos(nPos);
				oValue.arrItems.push_back(ParseValue(oLexer));
			}
		}
		else if (CPdfLexer::IsNumber(sToken))
		{
			oValue.eType = CPdfValue::Number;
			oValue.dNumber = std::atof(sToken.c_str());
			const size_t nPos = oLexer.Pos();
			if (CPdfLexer::IsNumber(oLexer.Next()) && "R" == oLexer.Next())
			{
				oValue.eType = CPdfValue::Ref;
				oValue.nRef = std::atoi(sToken.c_str());
			}
			else
				oLexer.SetPos(nPos);
		}
		else if (!sToken.empty())
		{
			oValue.eType = '/' == sToken[0] ? CPdfValue::Name : ('(' == sToken[0] || '<' == sToken[0]) ? CPdfValue::String : CPdfValue::Keyword;
			oValue.sText = sToken;
		}
		return oValue;
	}

	std::string Inflate(const std::string& sData)
	{
		z_stream oStream;
		memset(&oStream, 0, sizeof(oStream));
		if (Z_OK != inflateInit(&oStream))
			return "";
		oStream.next_in  = (Bytef*)sData.data();
		oStream.avail_in = (uInt)sData.size();
		std::string sRes;
		char pBuffer[4096];
		for (int nRes = Z_OK; Z_OK == nRes;)
		{
			oStream.next_out  = (Bytef*)pBuffer;
			oStream.avail_out = sizeof(pBuffer);
			nRes = inflate(&oStream, Z_NO_FLUSH);
			sRes.append(pBuffer, sizeof(pBuffer) - oStream.avail_out);
		}
		inflateEnd(&oStream);
		return sRes;
	}
}

namespace PdfTest
{
	const CPdfValue& CPdfValue::operator[](const std::string& sKey) const
	{
		static const CPdfValue oNull;
		auto it = mDict.find(sKey);
		return mDict.end() == it ? oNull : it->second;
	}

	std::vector<double> CPdfValue::Numbers() const
	{
		std::vector<double> arrRes;
		for (const CPdfValue& oItem : arrItems)
			arrRes.push_back(oItem.dNumber);
		return arrRes;
	}

	CPdfObjects::CPdfObjects(const std::string& sPdf)
	{
		CPdfLexer oLexer(sPdf);
		while (true)
		{
			const std::string sNumber = oLexer.Next();
			if (!CPdfLexer::IsNumber(sNumber))
				break; // xref, trailer, startxref or the end of the file
			oLexer.Next(); // generation
			if ("obj" != oLexer.Next())
				break;
			const int nObj = std::atoi(sNumber.c_str());
			m_mObjects[nObj] = ParseValue(oLexer);

			if ("stream" != oLexer.Next())
				continue; // that was endobj
			size_t nStart = oLexer.Pos();
			if (nStart < sPdf.size() && '\r' == sPdf[nStart])
				++nStart;
			if (nStart < sPdf.size() && '\n' == sPdf[nStart])
				++nStart;
			const size_t nEnd = sPdf.find("endstream", nStart);
			if (std::string::npos == nEnd)
				break;
			m_mStreams[nObj] = sPdf.substr(nStart, nEnd - nStart);
			oLexer.SetPos(nEnd + std::strlen("endstream"));
			oLexer.Next(); // endobj
		}
	}

	const CPdfValue& CPdfObjects::Object(int nObj) const
	{
		static const CPdfValue oNull;
		auto it = m_mObjects.find(nObj);
		return m_mObjects.end() == it ? oNull : it->second;
	}

	const CPdfValue& CPdfObjects::Resolve(const CPdfValue& oValue) const
	{
		return CPdfValue::Ref == oValue.eType ? Object(oValue.nRef) : oValue;
	}

	std::string CPdfObjects::Stream(const CPdfValue& oRef) const
	{
		if (CPdfValue::Ref != oRef.eType)
			return "";
		auto it = m_mStreams.find(oRef.nRef);
		if (m_mStreams.end() == it)
			return "";
		const CPdfValue& oFilter = Object(oRef.nRef)["/Filter"];
		const std::string sFilter = oFilter.arrItems.empty() ? oFilter.sText : oFilter.arrItems[0].sText;
		return "/FlateDecode" == sFilter ? Inflate(it->second) : it->second;
	}

	const CPdfValue& CPdfObjects::Page() const
	{
		for (const auto& oPair : m_mObjects)
			if ("/Page" == oPair.second["/Type"].sText)
				return oPair.second;
		return Object(-1);
	}

	std::string CPdfObjects::PageContent() const
	{
		const CPdfValue& oContents = Page()["/Contents"];
		if (CPdfValue::Ref == oContents.eType)
			return Stream(oContents);
		std::string sRes;
		for (const CPdfValue& oPart : oContents.arrItems)
			sRes += Stream(oPart) + "\n";
		return sRes;
	}

	size_t CPdfObjects::Count(const std::string& sKey, const std::string& sName) const
	{
		size_t nCount = 0;
		for (const auto& oPair : m_mObjects)
			if (sName == oPair.second[sKey].sText)
				++nCount;
		return nCount;
	}

	std::vector<CPdfOperation> ParseContent(const std::string& sContent)
	{
		std::vector<CPdfOperation> arrRes;
		std::vector<std::string> arrOperands;
		CPdfLexer oLexer(sContent);
		for (std::string sToken = oLexer.Next(); !sToken.empty(); sToken = oLexer.Next())
		{
			if (CPdfLexer::IsOperator(sToken))
			{
				arrRes.push_back({ sToken, arrOperands });
				arrOperands.clear();
			}
			else
				arrOperands.push_back(sToken);
		}
		return arrRes;
	}
}
