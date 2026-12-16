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

#include "Text.h"
#include "../../Common/SimpleTypes_Shared.h"
#include "../../../DesktopEditor/common/StringExt.h"

#include "../../XlsbFormat/Biff12_structures/RichStr.h"

#include <cfloat>
#include <clocale>
#include <cstdint>

namespace
{
	// The exact fast path of strtod (Clinger, 1990), for the plain decimals that make up almost every number in a sheet:
	// an optional '-', digits with an optional fraction, nothing else, at most 15 significant digits and at most 22
	// fraction digits. The digits are then an exact double below 2^53 and 10^n is an exact double, so one division
	// gives the correctly rounded value, which is what atof returns. Anything else returns false and goes to atof.
	bool TextXlsbExactDecimal(const char* p, double& dResult)
	{
		// Needs double arithmetic without excess precision, and IEEE rounding (not -ffast-math); otherwise atof decides.
#if defined(FLT_EVAL_METHOD) && FLT_EVAL_METHOD == 0 && !defined(__FAST_MATH__)
		static const double c_arPow10[] = { 1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
											1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };
		const bool bNegative = (*p == '-');
		if (bNegative)
			++p;
		uint64_t nMantissa = 0;
		int nDigits = 0;    // significant digits; leading zeros do not count
		int nFraction = 0;  // digits after the point
		bool bAny = false;
		for (; *p >= '0' && *p <= '9'; ++p)
		{
			bAny = true;
			if (nMantissa == 0 && *p == '0')
				continue;
			if (++nDigits > 15)
				return false;
			nMantissa = nMantissa * 10 + (uint64_t)(*p - '0');
		}
		if (*p == '.')
		{
			// atof reads the point of the current locale.
			const char* sPoint = localeconv()->decimal_point;
			if (sPoint[0] != '.' || sPoint[1] != '\0')
				return false;
			for (++p; *p >= '0' && *p <= '9'; ++p)
			{
				bAny = true;
				++nFraction;
				if (nMantissa == 0 && *p == '0')
					continue;
				if (++nDigits > 15)
					return false;
				nMantissa = nMantissa * 10 + (uint64_t)(*p - '0');
			}
		}
		if (!bAny || *p != '\0' || nFraction > 22)
			return false;
		double dValue = (double)nMantissa;
		if (nFraction > 0)
			dValue /= c_arPow10[nFraction];
		dResult = bNegative ? -dValue : dValue;
		return true;
#else
		(void)p;
		(void)dResult;
		return false;
#endif
	}
}

namespace OOX
{
	namespace Spreadsheet
	{
		CStringXLSB::CStringXLSB(_UINT32 nSize)
		{
			m_nSize = nSize;
			m_sBuffer = new WCHAR[m_nSize];
			Clean();
		}
		CStringXLSB::~CStringXLSB()
		{
			RELEASEARRAYOBJECTS(m_sBuffer);
		}
		void CStringXLSB::fromXML(XmlUtils::CXmlLiteReader& oReader, bool bPreserve)
		{
			oReader.GetTextWithHHHH(bPreserve, m_sBuffer, m_nSize, m_nLen);
		}
		// CXmlLiteReader::GetTextWithHHHH for an element with one text node or none.
		void CStringXLSB::fromText(const char* pText, bool bPreserve)
		{
			fromText(pText, nullptr != pText ? strlen(pText) : 0, bPreserve);
		}
		void CStringXLSB::fromText(const char* pText, size_t nText, bool bPreserve)
		{
			m_nLen = 0;
			if (nullptr != pText)
			{
				const char* pValueA = pText;
				if (!bPreserve)
				{
					pValueA += NSStringExt::FindFirstNotOfA(pValueA, " \n\r\t");
				}
				if ('\0' != pValueA[0])
				{
					// pValueA is inside the text here, so the rest of it is pText + nText - pValueA long.
					LONG nLenA = (LONG)(pText + nText - pValueA);
					checkBufferSize(NSFile::CUtf8Converter::GetUnicodeStringFromUTF8BufferSize(nLenA));
					LONG lOutputCount = 0;
					NSFile::CUtf8Converter::GetUnicodeStringFromUTF8WithHHHH((const BYTE*)pValueA, nLenA, m_sBuffer, lOutputCount);
					m_nLen = lOutputCount;
				}
			}
			if (!bPreserve)
			{
				m_nLen = NSStringExt::FindLastNotOf(m_sBuffer, m_nLen, L" \n\r\t") + 1;
			}
		}
		void CStringXLSB::fromStringA(const char* sVal)
		{
			LONG nLen = strlen(sVal);
			checkBufferSize(NSFile::CUtf8Converter::GetUnicodeStringFromUTF8BufferSize(nLen));
			NSFile::CUtf8Converter::GetUnicodeStringFromUTF8WithHHHH((const BYTE*)sVal, nLen, m_sBuffer, m_nLen);
		}
		LONG CStringXLSB::getUTF16Size()
		{
			return NSFile::CUtf8Converter::GetUtf16SizeFromUnicode(m_sBuffer, m_nLen);
		}
		void CStringXLSB::checkBufferSize(_UINT32 nRequired)
		{
			if(nRequired > m_nSize)
			{
				while(nRequired > m_nSize)
				{
					m_nSize *= 2;
				}
				RELEASEARRAYOBJECTS(m_sBuffer);
				m_sBuffer = new WCHAR[m_nSize];
			}
		}
		CTextXLSB::CTextXLSB(_UINT32 nSize):m_oValue(nSize)
		{
			Clean();
		}
		// The sheetData scanner reads <v> in SheetDataScan::CReader::ReadValue (OOXML/XlsxFormat/Worksheets/
		// SheetDataScanner.cpp) instead; keep both in step (OOXML/test/sheetdata_scanner.cpp compares them).
		void CTextXLSB::fromXML(XmlUtils::CXmlLiteReader& oReader, SimpleTypes::Spreadsheet::ECellTypeType eType)
		{
			ReadAttributes( oReader );

			if ( oReader.IsEmptyNode() )
			{
				fromEmptyElement(eType);
				return;
			}

			if(SimpleTypes::Spreadsheet::celltypeStr == eType || SimpleTypes::Spreadsheet::celltypeInlineStr == eType || SimpleTypes::Spreadsheet::celltypeDate == eType)
			{
				m_bIsInit = true;
				m_oValue.fromXML(oReader, SimpleTypes::xmlspacePreserve == m_oSpace.GetValue());
			}
			else
			{
				int nDepth = oReader.GetDepth();
				XmlUtils::XmlNodeType eNodeType = XmlUtils::XmlNodeType_EndElement;
				while (oReader.Read(eNodeType) && oReader.GetDepth() >= nDepth && XmlUtils::XmlNodeType_EndElement != eNodeType)
				{
					if (eNodeType == XmlUtils::XmlNodeType_Text)
					{
						const char* pVal = oReader.GetTextChar();
						if(pVal[0] == '\0')
							continue;
						fromTextNode(pVal, eType);
					}
				}
			}
		}
		// One text node of <v> for the types that are not strings (the loop body of fromXML).
		void CTextXLSB::fromTextNode(const char* pVal, SimpleTypes::Spreadsheet::ECellTypeType eType)
		{
			m_bIsInit = true;
			if(SimpleTypes::Spreadsheet::celltypeNumber == eType)
			{
				//todo RkNumber
				try
				{
					if (!TextXlsbExactDecimal(pVal, m_dValue))
						m_dValue = atof(pVal);
				}
				catch(...)
				{   //1.3912059045063478e-310
					//Lighting Load Calculation.xls
					(void)0;
				}
			}
			else if(SimpleTypes::Spreadsheet::celltypeSharedString == eType)
			{
				try
				{
					long nSmall;
					if (ParseSmallDecimal(pVal, nSmall))
						m_nValue = (int)nSmall;
					else
						m_nValue = atoi(pVal);
				}
				catch(...)
				{
					// not a number: keep the previous value
					(void)0;
				}
			}
			else if(SimpleTypes::Spreadsheet::celltypeError == eType)
			{
				if(strcmp("#NULL!", pVal) == 0)
				{
					m_nValue = 0x00;
				}
				else if(strcmp("#DIV/0!", pVal) == 0)
				{
					m_nValue = 0x07;
				}
				else if(strcmp("#VALUE!", pVal) == 0)
				{
					m_nValue = 0x0F;
				}
				else if(strcmp("#REF!", pVal) == 0)
				{
					m_nValue = 0x17;
				}
				else if(strcmp("#NAME?", pVal) == 0)
				{
					m_nValue = 0x1D;
				}
				else if(strcmp("#NUM!", pVal) == 0)
				{
					m_nValue = 0x24;
				}
				else if(strcmp("#N/A", pVal) == 0)
				{
					m_nValue = 0x2A;
				}
				else if(strcmp("#GETTING_DATA", pVal) == 0)
				{
					m_nValue = 0x2B;
				}
			}
			else if(SimpleTypes::Spreadsheet::celltypeBool == eType)
			{
				SimpleTypes::COnOff oOnOff;
				oOnOff.FromStringA(pVal);
				m_nValue = oOnOff.ToBool() ? 1 : 0;
			}
		}
		void CTextXLSB::fromEmptyElement(SimpleTypes::Spreadsheet::ECellTypeType eType)
		{
			m_bIsInit = SimpleTypes::Spreadsheet::celltypeStr == eType || SimpleTypes::Spreadsheet::celltypeInlineStr == eType;
		}
		void CTextXLSB::fromText(const char* pText, SimpleTypes::Spreadsheet::ECellTypeType eType)
		{
			fromText(pText, nullptr != pText ? strlen(pText) : 0, eType);
		}
		void CTextXLSB::fromText(const char* pText, size_t nText, SimpleTypes::Spreadsheet::ECellTypeType eType)
		{
			if(SimpleTypes::Spreadsheet::celltypeStr == eType || SimpleTypes::Spreadsheet::celltypeInlineStr == eType || SimpleTypes::Spreadsheet::celltypeDate == eType)
			{
				m_bIsInit = true;
				m_oValue.fromText(pText, nText, SimpleTypes::xmlspacePreserve == m_oSpace.GetValue());
				return;
			}
			if (nullptr == pText)
				return;
			// libxml2 reports a text node of blanks only (space, tab, LF, CR) as white space, which fromXML skips here.
			for (const char* p = pText; ; ++p)
			{
				const char c = *p;
				if (c == '\0')
					return;
				if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
					break;
			}
			fromTextNode(pText, eType);
		}
		void CTextXLSB::ReadAttributes(XmlUtils::CXmlLiteReader& oReader)
		{
			WritingElement_ReadAttributes_StartChar( oReader )

			if ( ReadAttribute(wsName, oReader.GetTextChar()) )
			{
				break;
			}

			WritingElement_ReadAttributes_EndChar( oReader )
		}
		bool CTextXLSB::ReadAttribute(const char* sName, const char* sValue)
		{
			if ( strcmp("xml:space", sName) == 0 )
			{
				m_oSpace.FromStringA(sValue);
				return true;
			}
			return false;
		}

		CText::CText(OOX::Document *pMain) : WritingElement(pMain) {}
		CText::~CText() {}
		void CText::fromXML(XmlUtils::CXmlNode& node)
		{
		}
		std::wstring CText::toXML() const
		{
			return _T("");
		}
		void CText::toXML(NSStringUtils::CStringBuilder& writer) const
		{
			writer.WriteString(_T("<t"));
			if(std::wstring::npos != m_sText.find('\x20') || std::wstring::npos != m_sText.find('\n') || std::wstring::npos != m_sText.find('\x9'))
				writer.WriteString(_T(" xml:space=\"preserve\""));
			writer.WriteString(_T(">"));
			if (!m_sText.empty())
				writer.WriteEncodeXmlStringHHHH(m_sText);
			writer.WriteString(_T("</t>"));
		}
		void CText::toXML2(NSStringUtils::CStringBuilder& writer, const wchar_t* name) const
		{
			writer.WriteString(_T("<"));
			writer.WriteString(name);
			if ((std::wstring::npos != m_sText.find('\x20') || std::wstring::npos != m_sText.find('\n') || std::wstring::npos != m_sText.find('\x9')))
				writer.WriteString(_T(" xml:space=\"preserve\""));
			writer.WriteString(_T(">"));
			if (!m_sText.empty())
				writer.WriteEncodeXmlStringHHHH(m_sText);
			writer.WriteString(_T("</"));
			writer.WriteString(name);
			writer.WriteString(_T(">"));
		}
		void CText::fromXML(XmlUtils::CXmlLiteReader& oReader)
		{
			ReadAttributes( oReader );

			if ( oReader.IsEmptyNode() )
				return;

			int nDepth = oReader.GetDepth();
			XmlUtils::XmlNodeType eNodeType = XmlUtils::XmlNodeType_EndElement;
			while (oReader.Read(eNodeType) && oReader.GetDepth() >= nDepth && XmlUtils::XmlNodeType_EndElement != eNodeType)
			{
				if (eNodeType == XmlUtils::XmlNodeType_Text ||
					eNodeType == XmlUtils::XmlNodeType_Whitespace || 
					eNodeType == XmlUtils::XmlNodeType_SIGNIFICANT_WHITESPACE ||
					eNodeType == XmlUtils::XmlNodeType_CDATA)
				{
					std::string sTemp = oReader.GetTextA();
					wchar_t* pUnicodes = nullptr;
					LONG lOutputCount = 0;
					NSFile::CUtf8Converter::GetUnicodeStringFromUTF8WithHHHH((BYTE*)sTemp.c_str(), (LONG)sTemp.length(), pUnicodes, lOutputCount);
					m_sText.append(pUnicodes);
					RELEASEARRAYOBJECTS(pUnicodes);
				}
			}

			trimString(m_sText, GetSpace());
		}
		void CText::fromBin(std::wstring& str)
		{
			m_sText = str;
			m_oSpace.Init();
			m_oSpace->SetValue(SimpleTypes::xmlspacePreserve);
		}
		std::wstring CText::ToString() const
		{
			return m_sText;
		}
		EElementType CText::getType() const
		{
			return et_x_t;
		}
		void CText::ReadAttributes(XmlUtils::CXmlLiteReader& oReader)
		{
			if ( oReader.GetAttributesCount() <= 0 )
				return;

			if ( !oReader.MoveToFirstAttribute() )
				return;

			std::wstring wsName = XmlUtils::GetNameNoNS(oReader.GetName());
			while( !wsName.empty() )
			{
				if ( _T("space") == wsName )
				{
					m_oSpace = oReader.GetText();
					break;
				}

				if ( !oReader.MoveToNextAttribute() )
					break;

				wsName = XmlUtils::GetNameNoNS(oReader.GetName());
			}

			oReader.MoveToElement();
		}
		void CText::trimString(std::wstring& sVal, SimpleTypes::EXmlSpace eSpace)
		{
			//NSStringExt::Replace(sVal, L"\t", L"");
			if(SimpleTypes::xmlspacePreserve != eSpace)
			{
				//trim ' ', '\r', '\n'
				int nLength		= (int)sVal.length();
				int nStartIndex = 0;
				int nEndIndex	= nLength - 1;

				for(int i = nStartIndex; i < nLength; ++i)
				{
					wchar_t cElem = sVal[i];
					if(' ' == cElem || '\n' == cElem || '\r' == cElem || '\t' == cElem)
						nStartIndex++;
					else
						break;
				} 
				for(int i = nEndIndex; i > nStartIndex; --i)
				{
					wchar_t cElem = sVal[i];
					if(' ' == cElem || '\n' == cElem || '\r' == cElem)
						nEndIndex--;
					else
						break;
				}
				if(0 != nStartIndex || nLength - 1 != nEndIndex)
				{
					if (nStartIndex <= nEndIndex)
						sVal = sVal.substr(nStartIndex, nEndIndex - nStartIndex + 1);
					else
						sVal.clear();
				}
			}
		}
		SimpleTypes::EXmlSpace CText::GetSpace() const
		{
			return m_oSpace.IsInit() ? m_oSpace->GetValue() : SimpleTypes::xmlspaceDefault;
		}

	} //Spreadsheet
} // OOX
