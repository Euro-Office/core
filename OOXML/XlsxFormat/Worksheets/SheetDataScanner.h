/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#pragma once

// A specialized reader for the <sheetData> of a worksheet, for the xlsx -> Editor.bin fast path.
//
// On that path x2t used to walk every row and cell through libxml2's xmlTextReader. For large sheets that walk is
// most of the conversion time. The cells of a sheet use a tiny part of XML, so a reader that knows the shape can go
// through the bytes directly.
//
// Output has to stay byte-identical, so the scanner only replaces how the XML is tokenized. It hands the same
// attribute names and the same decoded, NUL-terminated values to the same functions the libxml2 path calls
// (CRowXLSB::ReadAttribute, CCellXLSB::ReadAttribute, CTextXLSB, CFormulaXLSB), and the same toXLSB writers
// produce the records.
//
// The work is split in two passes:
//
// 1. Check() reads the whole worksheet file once. It accepts only a strict subset of XML: UTF-8, no DTD, no
//    comments, CDATA sections or processing instructions, only the predefined and numeric character references,
//    declared namespace prefixes, ASCII names, and limits far below libxml2's own. A document in that subset is
//    well-formed, so libxml2 reads it without a fatal error, and what the libxml2 path writes depends only on the
//    content. Inside <sheetData> it also refuses the few shapes whose libxml2 handling depends on reader quirks
//    (inline strings <is>, elements inside <v> or <f>, an empty <v> with xml:space).
// 2. CReader then walks the content of <sheetData> and fills the row and cell objects. It runs only on content
//    that passed Check(), so it never has to report an error.
//
// libxml2 still reads the rest of the worksheet: CDocument gives it the file with the content of <sheetData> cut
// out. When Check() refuses a document, nothing changes: the worksheet is read from the file by libxml2 as before.

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace OOX
{
	namespace Spreadsheet
	{
		class CRowXLSB;
		class CCellXLSB;
		class CTextXLSB;
		class CFormulaXLSB;

		namespace SheetDataScan
		{
			// The scanner is on unless the environment variable EO_X2T_SHEETDATA_SCANNER is "0".
			bool IsEnabled();
			// For tests: 1 forces the scanner on, 0 off, -1 goes back to the environment.
			void SetEnabledOverride(int nOverride);

			enum EResult
			{
				resultScan,          // the scanner can read the sheetData of this document
				resultNoSheetData,   // well within the subset, but there is no non-empty sheetData to read
				resultUnsupported    // outside the subset: leave the document to libxml2
			};

			// Byte offsets of the content of the first <sheetData> under the root, relative to the checked data.
			struct CPlan
			{
				size_t nContentBegin = 0;   // just after the '>' of the start tag
				size_t nContentEnd = 0;     // at the '<' of the end tag
			};

			// Pass 1. pData/nLen are the bytes libxml2 would be given.
			EResult Check(const char* pData, size_t nLen, CPlan& oPlan);

			// A worksheet file the scanner has taken.
			class CDocument
			{
			public:
				CDocument();
				~CDocument();

				// Reads the file the way XmlUtils::CXmlLiteReader::FromFile does and checks it. Returns true when the
				// scanner takes the sheetData; GetStrippedXml() is then what libxml2 has to read instead of the file.
				bool Open(const std::wstring& sPath);
				// The same for bytes already in memory (as CXmlLiteReader::FromFile would have them, before its left trim).
				bool OpenData(const char* pData, size_t nLen);

				const std::string& GetStrippedXml() const;
				void ReleaseStrippedXml();
				// The sheetData content. It is the document's own copy: CReader decodes values in place.
				char* GetContentBegin();
				char* GetContentEnd();

			private:
				bool Prepare();

				std::unique_ptr<char[]> m_pData;
				size_t m_nLen;
				size_t m_nStart;         // first byte libxml2 is given (CXmlLiteReader::FromFile skips leading blanks)
				CPlan m_oPlan;           // relative to m_nStart
				std::string m_sStripped;
			};

			// Pass 2: a pull reader over the content of a <sheetData> that passed Check().
			//
			//	while (oReader.NextRow())
			//	{
			//		oReader.ReadRow(oRow);
			//		while (oReader.NextCell())
			//			oReader.ReadCell(oCell);
			//	}
			//
			// The calls mirror the libxml2 loop (ReadNextSiblingNode, then fromXML), so a row default or a column
			// default can be set between NextRow/NextCell and ReadRow/ReadCell exactly as before.
			class CReader
			{
			public:
				// Reads [pBegin, pEnd) once. Decodes values in place (a decoded value is never longer than its source) and
				// writes their terminating NULs over bytes it has already passed, so the range is changed while it is read.
				CReader(char* pBegin, char* pEnd);

				// Moves to the next <row> of the sheetData. Elements that are not rows are skipped.
				bool NextRow();
				// Applies the attributes of the current <row>.
				void ReadRow(CRowXLSB& oRow);
				// True when the current <row> was written as an empty element (<row .../>).
				bool IsRowEmpty() const;
				// Moves to the next <c> of the current row. Returns false at the end of the row.
				bool NextCell();
				// Reads the current <c>: its attributes, <v> and <f>.
				void ReadCell(CCellXLSB& oCell);

			private:
				struct CAttribute
				{
					char* pName;
					size_t nName;
					char* pValue;
					size_t nValue;
					bool bDecoded;   // the value is already decoded and terminated
				};
				struct CTag
				{
					const char* pLocal;
					size_t nLocal;
					bool bEmpty;
					std::vector<CAttribute> arAttributes;
				};

				void SkipText();
				void SkipEndTag();
				void SkipElement();
				void ParseStartTag();
				bool IsTag(const char* sLocal, size_t nLocal) const;
				const char* AttributeName(CAttribute& oAttribute);
				const char* AttributeValue(CAttribute& oAttribute);
				// Reads the text of the current element up to its end tag and consumes the end tag. Returns the decoded,
				// NUL-terminated text, or nullptr when the element has no text at all. nLen is its length: checked content
				// has no NUL (no raw byte 0, no &#0;), so it is what strlen would return.
				const char* ReadElementText(size_t& nLen);
				void ReadValue(CTextXLSB& oValue, int eCellType);
				void ReadFormula(CFormulaXLSB& oFormula);
				void FinishRow();
				void FinishCell();

				char* m_p;
				char* m_pEnd;
				CTag m_oTag;
				bool m_bInRow;        // inside a non-empty <row>, before its end tag
				bool m_bRowEmpty;
				bool m_bCellPending;  // NextCell returned true and ReadCell was not called yet
				std::string m_sText;   // text that ends at m_pEnd, where there is no byte left to terminate it in place
			};
		}
	}
}
