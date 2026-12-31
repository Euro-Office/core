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
#pragma once

#include "../SharedStrings/Si.h"
#include "../../Common/SimpleTypes_Shared.h"
#include "../../../MsBinaryFile/XlsFile/Format/Logic/Biff_structures/CellRef.h"
#include "../../../MsBinaryFile/XlsFile/Format/Binary/CFStreamCacheReader.h"
#include "../../../MsBinaryFile/XlsFile/Format/Binary/CFStreamCacheWriter.h"

namespace NSBinPptxRW
{
	class CBinaryFileReader;
	class CXlsbBinaryWriter;
}
namespace NSFile
{
	class CStreamWriter;
}
namespace OOX
{
	namespace Spreadsheet
	{
		namespace SheetDataScan
		{
			class CDocument;
		}
	}
}

class CSVWriter;

//--------------------------------------------------------------------------------------------
namespace OOX
{
	namespace Spreadsheet
	{
		class CCommentItem;

		class CFormulaXLSB
		{
		public:
			CFormulaXLSB();
			void Clean();
			void fromXML(XmlUtils::CXmlLiteReader& oReader);
			_UINT32 getXLSBSize();
			_UINT16 toXLSB(NSBinPptxRW::CXlsbBinaryWriter& oStream, bool bIsBlankFormula);
			void toXLSBExt(NSBinPptxRW::CXlsbBinaryWriter& oStream);
			// One attribute of <f>, as ReadAttributes applies it (sName is the qualified name).
			void ReadAttribute(const char* sName, const char* sValue);

			bool m_bIsInit;
			CStringXLSB m_oFormula;
			SimpleTypes::Spreadsheet::CCellFormulaType m_oT;
			_INT32 m_nSi;
			CStringXLSB m_oRef;
			CStringXLSB m_oR1;
			CStringXLSB m_oR2;
			SimpleTypes::COnOff m_oAca;
			SimpleTypes::COnOff m_oBx;
			SimpleTypes::COnOff m_oCa;
			SimpleTypes::COnOff m_oDel1;
			SimpleTypes::COnOff m_oDel2;
			SimpleTypes::COnOff m_oDt2D;
			SimpleTypes::COnOff m_oDtr;
		protected:
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);
		};

		class CCellXLSB
		{
		public:
			CCellXLSB();
			void Clean();
			void fromXML(XmlUtils::CXmlLiteReader& oReader);
			// bDate1904: the workbook counts dates from 1904 (workbookPr/@date1904)
			void toXLSB(NSBinPptxRW::CXlsbBinaryWriter& oStream, bool bDate1904 = false);
			// One attribute of <c>, as ReadAttributes applies it (sName is the qualified name).
			void ReadAttribute(const char* sName, const char* sValue);

			_UINT32 m_nCol;
			_UINT32 m_nStyle;
			SimpleTypes::Spreadsheet::CCellTypeType m_oType;
			SimpleTypes::COnOff m_oShowPhonetic;

			CTextXLSB m_oValue;
			CFormulaXLSB m_oFormula;
			nullable<CSi> m_oRichText;
			
			nullable_uint m_oCellMetadata;
			nullable_uint m_oValueMetadata;
		protected:
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);
		};

		class CRowXLSB
		{
		public:
			CRowXLSB();
			void Clean();
			void fromXMLToXLSB(XmlUtils::CXmlLiteReader& oReader, NSBinPptxRW::CXlsbBinaryWriter& oStream, CCellXLSB& oCell);
			// Reads the attributes of the current <row> without writing anything.
			void fromXMLAttributes(XmlUtils::CXmlLiteReader& oReader);
			void toXLSB(NSBinPptxRW::CXlsbBinaryWriter& oStream);
			// One attribute of <row>, as ReadAttributes applies it (sName is the qualified name). EndAttributes runs after
			// the last one, and only when the row has attributes.
			void ReadAttribute(const char* sName, const char* sValue, bool& hasHt);
			void EndAttributes(bool hasHt);
		public:
			_UINT32 m_nR;
			_UINT32 m_nS;
			SimpleTypes::COnOff m_oCustomFormat;
			double m_dHt;
			SimpleTypes::COnOff m_oHidden;
			SimpleTypes::COnOff m_oCustomHeight;
			BYTE m_nOutlineLevel;
			SimpleTypes::COnOff m_oCollapsed;
			SimpleTypes::COnOff m_oThickBot;
			SimpleTypes::COnOff m_oThickTop;
			SimpleTypes::COnOff m_oPh;
		protected:
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);
		};

		struct sharedFormula
		{
			std::vector<XLS::CellRef> shrFmla;
			std::vector<std::pair<XLS::CellRangeRef, XLS::CellRef>> arrfmla;
		};
		class CFormula : public WritingElement
		{
		public:
			WritingElement_AdditionMethods(CFormula)
			CFormula();
			virtual ~CFormula();

			virtual void fromXML(XmlUtils::CXmlNode& node);
			virtual std::wstring toXML() const;

			virtual void toXML(NSStringUtils::CStringBuilder& writer) const;
			virtual void fromXML(XmlUtils::CXmlLiteReader& oReader);

			void fromXLSB (NSBinPptxRW::CBinaryFileReader& oStream);
			void fromXLSBExt (NSBinPptxRW::CBinaryFileReader& oStream, _UINT16 nFlags);
            void fromBin(XLS::StreamCacheReaderPtr& reader, XLS::CFRecordPtr& record);
            void fromBin(XLS::BaseObjectPtr& obj, SimpleTypes::Spreadsheet::ECellFormulaType eType);
			void toXls(XLS::BaseObjectPtr& obj);
            void toBin(XLS::BaseObjectPtr& obj);
            void toBin(XLS::CFRecordPtr& record, const XLS::CellRef& cellBaseRef);

			virtual EElementType getType () const;

		private:
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);

		public:
			nullable<SimpleTypes::COnOff>							m_oAca;
			nullable<SimpleTypes::COnOff>							m_oBx;
			nullable<SimpleTypes::COnOff>							m_oCa;
			nullable<SimpleTypes::COnOff>							m_oDel1;
			nullable<SimpleTypes::COnOff>							m_oDel2;
			nullable<SimpleTypes::COnOff>							m_oDt2D;
			nullable<SimpleTypes::COnOff>							m_oDtr;
			nullable<std::wstring>									m_oR1;
			nullable<std::wstring>									m_oR2;
			nullable<std::wstring>									m_oRef;
			nullable<SimpleTypes::CUnsignedDecimalNumber>			m_oSi;
			nullable<SimpleTypes::Spreadsheet::CCellFormulaType>	m_oT;

			std::wstring m_sText;
		};

		class CData : public WritingElement
		{
		public:
			WritingElement_AdditionMethods(CData)
			CData(bool bFormulaPresent);
			virtual ~CData();

			virtual void fromXML(XmlUtils::CXmlNode& node);
			virtual std::wstring toXML() const;

			virtual void toXML(NSStringUtils::CStringBuilder& writer) const;

			virtual void fromXML(XmlUtils::CXmlLiteReader& oReader);
					void fromXML2(XmlUtils::CXmlLiteReader& oReader);

			virtual EElementType getType () const;

		private:
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);
			void dump(const std::wstring &text);

			nullable_bool	bBold;
			nullable_bool	bItalic;
			nullable_bool	bUnderline;
			nullable_bool	bSubscript;
			nullable_bool	bSuperscript;
			nullable_string sColor;
			nullable_int	nFontSize;
			bool bFormula = false;

		public:
			nullable<SimpleTypes::Spreadsheet::CCellTypeType>	m_oType;
			nullable<CSi>										m_oRichText;
			nullable<CText>										m_oValue;
		};

		class CCell : public WritingElement
		{
		public:
			WritingElement_AdditionMethods(CCell)
			CCell(OOX::Document *pMain = nullptr);
			virtual ~CCell();

			virtual void fromXML(XmlUtils::CXmlNode& node);
			virtual std::wstring toXML() const;

			virtual void toXML(NSStringUtils::CStringBuilder& writer) const;
			virtual void fromXML(XmlUtils::CXmlLiteReader& oReader);

			void fromXLSB (NSBinPptxRW::CBinaryFileReader& oStream, _UINT16 nType, _UINT32 nRow);
            void fromBin(XLS::BaseObjectPtr& obj);
            // nNextCol: in, the column of a BrtShort* cell record, which has none; out, the column after this record's column
            // (unchanged when the record is too short for its column; at most 16384, may be negative after a damaged column)
            bool fromBin(XLS::StreamCacheReaderPtr& reader, _INT64& nNextCol);
			XLS::BaseObjectPtr toBin(sharedFormula &sharedFormulas);
			void toXLS(XLS::BaseObjectPtr cellPtr);
            void toBin(XLS::StreamCacheWriterPtr& writer);

			virtual EElementType getType () const;

			bool isInitRef() const;
			std::wstring getRef() const;
			void setRef(const std::wstring& sRef);
			bool getRowCol(int& nRow, int& nCol) const;
			void setRowCol(int nRow, int nCol);

			static bool parse3DRef(const std::wstring& sRef, std::wstring& workbook, std::wstring& sheetFrom, std::wstring& sheetTo, int& nRow1, int& nCol1, int& nRow2, int& nCol2);
			static bool parseRef(std::wstring sRef, int& nRow, int& nCol);
			static bool parseRefA(const char* sRef, int& nRow, int& nCol);
			static bool parseRefColA(const char* sRef, _UINT32& nCol);
			static std::wstring combineRef(int nRow, int nCol);
		private:
			void PrepareForBinaryWriter();
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);
            void ReadAttributes(XLS::BaseObjectPtr& obj);
            void ReadTableBinPart(XLS::StreamCacheReaderPtr& reader);
            bool ReadCellInfo(XLS::CFRecordPtr& record, _INT64& nCol, bool bColumn = true);
            void WriteCellInfo(XLS::CFRecordPtr& record);
            void ReadValue(XLS::CFRecordPtr& record, XLS::CFRecordType::TypeId typeId);
            void ReadComment(XmlUtils::CXmlLiteReader& oReader, CCommentItem* pComment);
			bool checkArrayCell(XLS::CellRef &cellref, const sharedFormula& ArrFmlas);

			void AfterRead();
	//----------- 2003
			void After2003Read();

			nullable<CCommentItem> pCommentItem;
			nullable_string sStyleId;
			nullable_string sArrayRange;
			nullable_string sHyperlink;
			nullable_int iColIndex;
			nullable_int iAcross;
			nullable_int iDown;
		public:
			nullable<SimpleTypes::Spreadsheet::CCellTypeType>	m_oType;
			nullable<SimpleTypes::COnOff> m_oShowPhonetic;
			nullable_uint			m_oStyle;
			nullable_uint			m_oCellMetadata;
			nullable_uint			m_oValueMetadata;

			nullable<std::string>	m_oRef;
			nullable_uint			m_oRow;
			nullable_uint			m_oCol;
			nullable<CFormula>		m_oFormula;
			nullable<CSi>			m_oRichText;
			nullable<CText>			m_oValue;
//-----------------------------
            //number of repetitions to store identical ones in one
            nullable_uint           m_oRepeated;
			nullable_string			m_oCacheValue;
		};

		//raw:
		//<extLst>
		class CRow : public WritingElementWithChilds<CCell>
		{
		public:
			WritingElement_AdditionMethods(CRow)
			CRow(OOX::Document *pMain = nullptr);
			virtual ~CRow();

			virtual void fromXML(XmlUtils::CXmlNode& node);
			virtual std::wstring toXML() const;
			virtual void toXML(NSStringUtils::CStringBuilder& writer) const;

			void toXMLStart(NSStringUtils::CStringBuilder& writer) const;
			void toXMLEnd(NSStringUtils::CStringBuilder& writer) const;
			virtual void fromXML(XmlUtils::CXmlLiteReader& oReader);
			void fromXMLToXLSB(XmlUtils::CXmlLiteReader& oReader, NSBinPptxRW::CXlsbBinaryWriter& oStream, CCellXLSB& oCell);
			void fromXLSB (NSBinPptxRW::CBinaryFileReader& oStream, _UINT16 nType);
			void toXLSB (NSBinPptxRW::CXlsbBinaryWriter& oStream) const;

            void fromBin(XLS::BaseObjectPtr& obj);
            void fromBin(XLS::StreamCacheReaderPtr& reader);
            XLS::BaseObjectPtr toBin(sharedFormula &sharedFormulas);
			XLS::BaseObjectPtr toXLS();
            void toBin(XLS::StreamCacheWriterPtr& writer);
            void WriteAttributes(XLS::StreamCacheWriterPtr& writer);
            //delete stored cells and cache data to save memory
            void storeXmlCache();
			virtual EElementType getType () const;

		private:
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);
            void ReadAttributes(XLS::CFRecordPtr& oReader);
			void ReadAttributes(XLS::BaseObjectPtr& obj);
			void CheckIndex();
            bool compressCell(CCell* pCell);
            //xml cache so as not to store cells
            nullable_string           m_oDataCache;

		public:
			nullable<SimpleTypes::COnOff>					m_oCollapsed;
			nullable<SimpleTypes::COnOff>					m_oCustomFormat;
			nullable<SimpleTypes::COnOff>					m_oCustomHeight;
			nullable<SimpleTypes::COnOff>					m_oHidden;
			nullable<SimpleTypes::CDouble>					m_oHt;
			nullable<SimpleTypes::CUnsignedDecimalNumber>	m_oOutlineLevel;
			nullable<SimpleTypes::COnOff>					m_oPh;
			nullable<SimpleTypes::CUnsignedDecimalNumber>	m_oR;
			nullable<SimpleTypes::CUnsignedDecimalNumber>	m_oS;
			nullable<SimpleTypes::COnOff>					m_oThickBot;
			nullable<SimpleTypes::COnOff>					m_oThickTop;
			nullable<SimpleTypes::CDouble>					m_oDyDescent;
            //number of repetitions to compress empty strings
            nullable_uint           m_oRepeated;
		};

		class CSheetData  : public WritingElementWithChilds<CRow>
		{
		public:
			WritingElement_AdditionMethods(CSheetData)
            //WritingElement_XlsbConstructors(CSheetData)
			CSheetData(OOX::Document *pMain = nullptr);
			virtual ~CSheetData();

			virtual void fromXML(XmlUtils::CXmlNode& node);
			virtual std::wstring toXML() const;

			virtual void toXML(NSStringUtils::CStringBuilder& writer) const;
			virtual void toXMLStart(NSStringUtils::CStringBuilder& writer) const;
			virtual void toXMLEnd(NSStringUtils::CStringBuilder& writer) const;
            //add cached xml string value to save memory
            void AddRowToCache(CRow &row);

			virtual void fromXML(XmlUtils::CXmlLiteReader& oReader);
			void fromXLSB (NSBinPptxRW::CBinaryFileReader& oStream, _UINT16 nType, CSVWriter* pCSVWriter, NSFile::CStreamWriter& oStreamWriter);
            void fromBin(XLS::BaseObjectPtr& obj);
            void fromBin(XLS::StreamCacheReaderPtr& reader);
			XLS::BaseObjectPtr toBin();
			XLS::BaseObjectPtr toXLS();
            void toBin(XLS::StreamCacheWriterPtr& writer);

			virtual EElementType getType () const;

			nullable<SimpleTypes::CUnsignedDecimalNumber>	m_oXlsbPos;
			// Set by CWorksheet::read when the sheetData scanner reads this element's content (xlsx -> Editor.bin only).
			SheetDataScan::CDocument*	m_pScan = nullptr;

			std::map<int, std::map<int, unsigned int>>	m_mapStyleMerges2003; // map(row, map(col, style))
			void StyleFromMapStyleMerges2003(std::map<int, unsigned int> &mapStyleMerges);
			void AfterRead();
            void ClearSharedFmlaRefs();

		private:
			void fromXLSBToXmlCell (CCell& pCell, CSVWriter* pCSVWriter, NSFile::CStreamWriter& oStreamWriter);
			void fromXLSBToXmlRowStart (CRow* pRow, CSVWriter* pCSVWriter, NSFile::CStreamWriter& oStreamWriter);
			void fromXLSBToXmlRowEnd (CRow* pRow, CSVWriter* pCSVWriter, NSFile::CStreamWriter& oStreamWriter, bool bLastRow = false);
			void ReadAttributes(XmlUtils::CXmlLiteReader& oReader);
            bool compressRow(CRow* pRow);
            nullable<NSStringUtils::CStringBuilder>  m_oDataCache;
	// spreadsheets 2003

			nullable_string m_sStyleID;
			nullable_double m_dDefaultColumnWidth;
			nullable_double m_dDefaultRowHeight;
			nullable_int m_nExpandedColumnCount;
			nullable_int m_nExpandedRowCount;
			nullable_int m_nFullColumns;
			nullable_int m_nFullRows;
		};

	} //Spreadsheet
} // namespace OOX

