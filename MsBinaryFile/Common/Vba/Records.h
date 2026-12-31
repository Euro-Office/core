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

#include "VbaRecordType.h"
#include "VbaBinary.h"

#include "../../../OOXML/DocxFormat/Media/ActiveX.h"

#include <boost/shared_array.hpp>

namespace VBA
{
	using ActiveXObjectPtr = std::shared_ptr<OOX::ActiveXObject>;

	typedef _UINT32 OLE_COLOR; // TODO -> RgbColorOrPaletteEntry(3) + OleColorType(1)

	struct _BooleanProperties
	{
		bool FORM_FLAG_ENABLED = false;
		bool FORM_FLAG_DESINKPERSISTED = false;
		bool FORM_FLAG_DONTSAVECLASSTABLE = false;
	};
	enum fmClickControlMode
	{
		fmClickControlModeInsertionPoint = 0,
		fmClickControlModeSelectThenInsert = 1,
		fmDblClickControlModeEditProperties = 2,
		fmClickControlModeInherit = 0xFE,
		fmClickControlModeDefault = 0xFF
	};
	struct DX_MODE
	{
		DX_MODE(_UINT32 flag);

		bool fInheritDesign;
		bool fDesign;
		bool fInheritShowToolbox;
		bool fShowToolbox;
		bool fInheritShowGrid;
		bool fShowGrid;
		bool fInheritSnapToGrid;
		bool fSnapToGrid;
		bool fInheritGridX;
		bool fInheritGridY;
		bool fInheritClickControl;
		bool fInheritDblClickControl;
		bool fInheritShowInvisible;
		bool fInheritShowTooltips;
		bool fShowTooltips;
		bool fInheritLayoutImmediate;
		bool fLayoutImmediate;
	};
	struct SITE_FLAG
	{
		SITE_FLAG(_UINT32 flag);

		bool fTabStop;
		bool fVisible;
		bool fDefault;
		bool fCancel;
		bool fStreamed;
		bool fAutoSize;
		bool fPreserveHeight;
		bool fFitToParent;
		bool fSelectChild;
		bool fPromoteControls;
	};
	struct TextPropsPropMask
	{
		TextPropsPropMask(_UINT32 mask);

		bool fFontName;
		bool fFontEffects;
		bool fFontHeight;
		bool fFontCharSet;
		bool fFontPitchAndFamily;
		bool fParagraphAlign;
		bool fFontWeight;
	};
	struct FormPropMask
	{
		FormPropMask(_UINT32 mask);

		bool fBackColor;
		bool fForeColor;
		bool fNextAvailableID;
		bool fBooleanProperties;
		bool fBorderStyle;
		bool fMousePointer;
		bool fScrollBars;
		bool fDisplayedSize;
		bool fLogicalSize;
		bool fScrollPosition;
		bool fGroupCnt;
		bool Reserved;
		bool fMouseIcon;
		bool fCycle;
		bool fSpecialEffect;
		bool fBorderColor;
		bool fCaption;
		bool fFont;
		bool fPicture;
		bool fZoom;
		bool fPictureAlignment;
		bool fPictureTiling;
		bool fPictureSizeMode;
		bool fShapeCookie;
		bool fDrawBuffer;
	};
	struct ClassInfoPropMask
	{
		ClassInfoPropMask(_UINT32 mask);

		bool fClsID;
		bool fDispEvent;
		bool fDefaultProg;;
		bool fClassFlags;
		bool fCountOfMethods;
		bool fDispidBind;
		bool fGetBindIndex;
		bool fPutBindIndex;
		bool fBindType;
		bool fGetValueIndex;
		bool fPutValueIndex;
		bool fValueType;
		bool fDispidRowset;
		bool fSetRowset;
	};
	struct SitePropMask
	{
		SitePropMask(_UINT32 mask);

		bool fName;
		bool fTag;
		bool fID;
		bool fHelpContextID;
		bool fBitFlags;
		bool fObjectStreamSize;
		bool fTabIndex;
		bool fClsidCacheIndex;
		bool fPosition;
		bool fGroupID;
		bool fControlTipText;
		bool fRuntimeLicKey;
		bool fControlSource;
		bool fRowSource;
	};
	struct DesignExtenderPropMask
	{
		DesignExtenderPropMask(_UINT32 mask);

		bool fBitFlags;
		bool fGridX;
		bool fGridY;
		bool fClickControlMode;
		bool fDblClickControlMode;
	};
	const std::wstring convert_string_icu(const char* buffer, const unsigned int& size, _UINT32 nCodePage);
	const std::wstring  guid2bstr(_GUID_ & guid);

	class BaseRecord;
	using BaseRecordPtr = std::shared_ptr<BaseRecord>;

	class BaseRecord
	{
	public:
		virtual BaseRecordPtr clone() = 0;
		virtual void load(CVbaFileStreamPtr stream) = 0;
		virtual RecordType get_type() = 0;
		virtual const std::string & getClassName() const = 0;
	};

#define BASE_STRUCTURE_DEFINE_CLASS_NAME(class_name)\
	private: \
	static const RecordType type = rt_##class_name; \
	public: \
        const std::string & getClassName() const { static std::string  str(#class_name); return str;}\
	virtual RecordType get_type() { return type; }

//--------------------------------------------------------------------------------------------------
	class StdFont : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(StdFont)
	public:
		StdFont() {}
		StdFont(CVbaFileStreamPtr stream);
		~StdFont() {}

		BaseRecordPtr clone();
		virtual void load(CVbaFileStreamPtr stream);

		_CP_OPT(_UINT32) FontHeight;
		_CP_OPT(unsigned char) FontCharSet;
		_CP_OPT(unsigned char) FontPitchAndFamily;
		_CP_OPT(unsigned char) ParagraphAlign;
		_CP_OPT(_UINT16) FontWeight;
		std::wstring sFontName;

		_CP_OPT(bool) bFontBold;
		_CP_OPT(bool) bFontItalic;
		_CP_OPT(bool) bFontUnderline;
		_CP_OPT(bool) bFontStrikeout;
		_CP_OPT(bool) bFontAutoColor;
	};
	using StdFontPtr = std::shared_ptr<StdFont>;
	
	class TextProps : public StdFont
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(TextProps)
	public:
		TextProps() {}
		TextProps(CVbaFileStreamPtr stream);
		~TextProps() {}

		BaseRecordPtr clone();
		virtual void load(CVbaFileStreamPtr stream);
	};
	using TextPropsPtr = std::shared_ptr<TextProps>;

	class AnsiString : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(AnsiString)
	public:
		AnsiString() {}
		AnsiString(CVbaFileStreamPtr stream);
		~AnsiString() {}

		BaseRecordPtr clone();
		virtual void load(CVbaFileStreamPtr stream);

		std::wstring value;
	};
	using AnsiStringPtr = std::shared_ptr<AnsiString>;
	
//--------------------------------------------------------------------------------------------------
	class Utf16String : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(Utf16String)
	public:
		Utf16String() {}
		Utf16String(CVbaFileStreamPtr stream);
		~Utf16String() {}

		BaseRecordPtr clone();
		virtual void load(CVbaFileStreamPtr stream);

		std::wstring value;
	};
	using Utf16StringPtr = std::shared_ptr<Utf16String>;
//--------------------------------------------------------------------------------------------------
	class PROJECTSYSKIND : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULESTREAMNAME)
	public:
		PROJECTSYSKIND(CVbaFileStreamPtr stream);
		~PROJECTSYSKIND() {}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 SysKind;
	};
	using PROJECTSYSKINDPtr = std::shared_ptr<PROJECTSYSKIND>;
//--------------------------------------------------------------------------------------------------
	class PROJECTCOMPATVERSION : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTCOMPATVERSION)
	public:
		PROJECTCOMPATVERSION(CVbaFileStreamPtr stream);
		~PROJECTCOMPATVERSION();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 CompatVersion;
	};
	using PROJECTCOMPATVERSIONPtr = std::shared_ptr<PROJECTCOMPATVERSION>;
//--------------------------------------------------------------------------------------------------
	class PROJECTLCID : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTLCID)
	public:
		PROJECTLCID(CVbaFileStreamPtr stream);
		~PROJECTLCID();
		BaseRecordPtr clone();


		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 Lcid;
	};
	using PROJECTLCIDPtr = std::shared_ptr<PROJECTLCID>;
//--------------------------------------------------------------------------------------------------
	class PROJECTLCIDINVOKE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTLCIDINVOKE)
	public:
		PROJECTLCIDINVOKE(CVbaFileStreamPtr stream);
		~PROJECTLCIDINVOKE();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 LcidInvoke;
	};
	using PROJECTLCIDINVOKEPtr = std::shared_ptr<PROJECTLCIDINVOKE>;
//--------------------------------------------------------------------------------------------------
	class PROJECTCODEPAGE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTCODEPAGE)
	public:
		PROJECTCODEPAGE(CVbaFileStreamPtr stream);
		~PROJECTCODEPAGE();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		unsigned short CodePage;
	};
	using PROJECTCODEPAGEPtr = std::shared_ptr<PROJECTCODEPAGE>;
//--------------------------------------------------------------------------------------------------
	class PROJECTNAME : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTNAME)
	public:
		PROJECTNAME(CVbaFileStreamPtr stream);
		~PROJECTNAME();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString ProjectName;
	};
	using PROJECTNAMEPtr = std::shared_ptr<PROJECTNAME>;
//--------------------------------------------------------------------------------------------------
	class PROJECTDOCSTRING : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTDOCSTRING)
	public:
		PROJECTDOCSTRING(CVbaFileStreamPtr stream);
		~PROJECTDOCSTRING();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString aDocString;
		Utf16String uDocString;
	};
	using PROJECTDOCSTRINGPtr = std::shared_ptr<PROJECTDOCSTRING>;
//--------------------------------------------------------------------------------------------------
	class PROJECTHELPFILEPATH : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTHELPFILEPATH)
	public:
		PROJECTHELPFILEPATH(CVbaFileStreamPtr stream);
		~PROJECTHELPFILEPATH();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		Utf16String HelpFile1;
		Utf16String HelpFile2;
	};
	using PROJECTHELPFILEPATHPtr = std::shared_ptr<PROJECTHELPFILEPATH>;
//--------------------------------------------------------------------------------------------------
	class PROJECTHELPCONTEXT : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTHELPCONTEXT)
	public:
		PROJECTHELPCONTEXT(CVbaFileStreamPtr stream);
		~PROJECTHELPCONTEXT();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 HelpContext;
	};
	using PROJECTHELPCONTEXTPtr = std::shared_ptr<PROJECTHELPCONTEXT>;
//--------------------------------------------------------------------------------------------------
	class PROJECTLIBFLAGS : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTLIBFLAGS)
	public:
		PROJECTLIBFLAGS(CVbaFileStreamPtr stream);
		~PROJECTLIBFLAGS();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 ProjectLibFlags;
	};
	using PROJECTLIBFLAGSPtr = std::shared_ptr<PROJECTLIBFLAGS>;
//--------------------------------------------------------------------------------------------------
	class PROJECTVERSION : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTVERSION)
	public:
		PROJECTVERSION(CVbaFileStreamPtr stream);
		~PROJECTVERSION();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 VersionMajor;
		_UINT16 VersionMinor;
	};
	using PROJECTVERSIONPtr = std::shared_ptr<PROJECTVERSION>;
//--------------------------------------------------------------------------------------------------
	class PROJECTCONSTANTS : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTCONSTANTS)
	public:
		PROJECTCONSTANTS(CVbaFileStreamPtr stream);
		~PROJECTCONSTANTS();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString aConstants;
		Utf16String uConstants;
	};
	using PROJECTCONSTANTSPtr = std::shared_ptr<PROJECTCONSTANTS>;
//--------------------------------------------------------------------------------------------------
	class REFERENCENAME : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(REFERENCENAME)
	public:
		REFERENCENAME(CVbaFileStreamPtr stream);
		~REFERENCENAME();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString aName;
		Utf16String uName;
	};
	using REFERENCENAMEPtr = std::shared_ptr<REFERENCENAME>;
//--------------------------------------------------------------------------------------------------
	class REFERENCEORIGINAL : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(REFERENCEORIGINAL)
	public:
		REFERENCEORIGINAL(CVbaFileStreamPtr stream);
		~REFERENCEORIGINAL();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString LibidOriginal;
	};
	using REFERENCEORIGINALPtr = std::shared_ptr<REFERENCEORIGINAL>;
//--------------------------------------------------------------------------------------------------
	class REFERENCEREGISTERED : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(REFERENCEREGISTERED)
	public:
		REFERENCEREGISTERED(CVbaFileStreamPtr stream);
		~REFERENCEREGISTERED();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString Libid;
	};
	using REFERENCEREGISTEREDPtr = std::shared_ptr<REFERENCEREGISTERED>;
//--------------------------------------------------------------------------------------------------
	class REFERENCEPROJECT : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(REFERENCEPROJECT)
	public:
		REFERENCEPROJECT(CVbaFileStreamPtr stream);
		~REFERENCEPROJECT();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 MajorVersion;
		_UINT16 MinorVersion;

		AnsiString LibidAbsolute;
		AnsiString LibidRelative;
	};
	using REFERENCEPROJECTPtr = std::shared_ptr<REFERENCEPROJECT>;
//--------------------------------------------------------------------------------------------------
	class REFERENCECONTROL : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(REFERENCECONTROL)
	public:
		REFERENCECONTROL(CVbaFileStreamPtr stream);
		~REFERENCECONTROL();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);
		
		AnsiString LibidTwiddled;
		AnsiString LibidExtended;

		REFERENCENAMEPtr NameRecordExtended;
		_GUID_ OriginalTypeLib;
	};
	using REFERENCECONTROLPtr = std::shared_ptr<REFERENCECONTROL>;
//--------------------------------------------------------------------------------------------------
	class PROJECTCOOKIE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTCOOKIE)
	public:
		PROJECTCOOKIE(CVbaFileStreamPtr stream);
		~PROJECTCOOKIE();
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		unsigned short Cookie;
	};
	using PROJECTCOOKIEPtr = std::shared_ptr<PROJECTCOOKIE>;
//-------------------------------------------------------------------------------------------------
	class MODULENAME : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULENAME)
	public:
		MODULENAME(CVbaFileStreamPtr stream)
		{
			MODULENAME::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString ModuleName;
	};
	using MODULENAMEPtr = std::shared_ptr<MODULENAME>;
//-----------------------------------------------------------------------------
	class MODULENAMEUNICODE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULENAMEUNICODE)
	public:
		MODULENAMEUNICODE(CVbaFileStreamPtr stream)
		{
			MODULENAMEUNICODE::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		Utf16String ModuleNameUnicode;
	};
	using MODULENAMEUNICODEPtr = std::shared_ptr<MODULENAMEUNICODE>;
//-----------------------------------------------------------------------------
	class MODULESTREAMNAME : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULESTREAMNAME)
	public:
		MODULESTREAMNAME(CVbaFileStreamPtr stream)
		{
			MODULESTREAMNAME::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString StreamName;
		Utf16String StreamNameUnicode;
	};
	using MODULESTREAMNAMEPtr = std::shared_ptr<MODULESTREAMNAME>;
//-----------------------------------------------------------------------------
	class MODULEDOCSTRING : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULEDOCSTRING)
	public:
		MODULEDOCSTRING(CVbaFileStreamPtr stream)
		{
			MODULEDOCSTRING::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		AnsiString DocString;
		Utf16String DocStringUnicode;
	};
	using MODULEDOCSTRINGPtr = std::shared_ptr<MODULEDOCSTRING>;
//-----------------------------------------------------------------------------
	class MODULEOFFSET : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULEOFFSET)
	public:
		MODULEOFFSET(CVbaFileStreamPtr stream)
		{
			MODULEOFFSET::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 TextOffset = 0xffffffff;
	};
	using MODULEOFFSETPtr = std::shared_ptr<MODULEOFFSET>;
//-----------------------------------------------------------------------------
	class MODULEHELPCONTEXT : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULEHELPCONTEXT)
	public:
		MODULEHELPCONTEXT(CVbaFileStreamPtr stream)
		{
			MODULEHELPCONTEXT::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_UINT32 HelpContext;
	};
	using MODULEHELPCONTEXTPtr = std::shared_ptr<MODULEHELPCONTEXT>;
//-----------------------------------------------------------------------------
	class MODULECOOKIE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULECOOKIE)
	public:
		MODULECOOKIE(CVbaFileStreamPtr stream)
		{
			MODULECOOKIE::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);
	};
	using MODULECOOKIEPtr = std::shared_ptr<MODULECOOKIE>;
//-----------------------------------------------------------------------------
	class MODULETYPE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULETYPE)
	public:
		MODULETYPE(CVbaFileStreamPtr stream)
		{
			MODULETYPE::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);
	};
	using MODULETYPEPtr = std::shared_ptr<MODULETYPE>;
//-----------------------------------------------------------------------------
	class MODULEREADONLY : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULEREADONLY)
	public:
		MODULEREADONLY(CVbaFileStreamPtr stream)
		{
			MODULEREADONLY::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);
	};
	using MODULEREADONLYPtr = std::shared_ptr<MODULEREADONLY>;
//-----------------------------------------------------------------------------
	class MODULEPRIVATE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULEPRIVATE)
	public:
		MODULEPRIVATE(CVbaFileStreamPtr stream)
		{
			MODULEPRIVATE::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);
	};
	using MODULEPRIVATEPtr = std::shared_ptr<MODULEPRIVATE>;
//------------------------------------------------------------------------------------
	class MODULE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(MODULE)
	public:
		MODULE(CVbaFileStreamPtr stream)
		{
			MODULE::load(stream);
		}
		BaseRecordPtr clone();
		virtual void load(CVbaFileStreamPtr stream);

		MODULENAMEPtr NameRecord;
		MODULENAMEUNICODEPtr NameUnicodeRecord;
		MODULESTREAMNAMEPtr StreamNameRecord;
		MODULEDOCSTRINGPtr DocStringRecord;
		MODULEOFFSETPtr OffsetRecord;
		MODULEHELPCONTEXTPtr HelpContextRecord;

		bool bReadOnly = false;
		bool bPrivate = false;
		bool bProceduralModule = false;
	};
	using MODULEPtr = std::shared_ptr<MODULE>;
//----------------------------------------------------------------------------------------
	class PROJECTINFORMATION : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTINFORMATION)
	public:
		PROJECTINFORMATION(CVbaFileStreamPtr stream)
		{
			load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		PROJECTSYSKINDPtr		SysKindRecord;
		PROJECTCOMPATVERSIONPtr	CompatVersionRecord;
		PROJECTLCIDPtr			LcidRecord;
		PROJECTLCIDINVOKEPtr	LcidInvokeRecord;
		PROJECTCODEPAGEPtr		CodePageRecord;
		PROJECTNAMEPtr			NameRecord;
		PROJECTDOCSTRINGPtr		DocStringRecord;
		PROJECTHELPFILEPATHPtr	HelpFilePathRecord;
		PROJECTHELPCONTEXTPtr	HelpContextRecord;
		PROJECTLIBFLAGSPtr		LibFlagsRecord;
		PROJECTVERSIONPtr		VersionRecord;
		PROJECTCONSTANTSPtr		ConstantsRecord;
	};
	using PROJECTINFORMATIONPtr = std::shared_ptr<PROJECTINFORMATION>;
//-----------------------------------------------------------------------------
	class REFERENCE : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(REFERENCE)
	public:
		REFERENCE(CVbaFileStreamPtr stream)
		{
			REFERENCE::load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		REFERENCENAMEPtr NameRecord;
		BaseRecordPtr ReferenceRecord;
	};
	using REFERENCEPtr = std::shared_ptr<REFERENCE>;
	class PROJECTREFERENCES : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTINFORMATION)
	public:
		PROJECTREFERENCES(CVbaFileStreamPtr stream)
		{
			load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		std::vector<REFERENCEPtr>	ReferenceArray;
	};
	using PROJECTREFERENCESPtr = std::shared_ptr<PROJECTREFERENCES>;
//----------------------------------------------------------------------------------------------
	class PROJECTMODULES : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(PROJECTMODULES)
	public:
		PROJECTMODULES(CVbaFileStreamPtr stream);
		~PROJECTMODULES();
		BaseRecordPtr clone();
		virtual void load(CVbaFileStreamPtr stream);

		std::vector<MODULEPtr> modules;
		PROJECTCOOKIEPtr ProjectCookieRecord;
	};
	using PROJECTMODULESPtr = std::shared_ptr<PROJECTMODULES>;
//------------------------------------------------------------------------------------------------
	//class ProjectModule : public BaseRecord
	//{
	//	BASE_STRUCTURE_DEFINE_CLASS_NAME(ProjectModule)
	//public:
	//	ProjectModule(CVbaFileStreamPtr stream)
	//	{
	//		load(stream);
	//	}
	//	BaseRecordPtr clone();

	//	virtual void load(CVbaFileStreamPtr stream);

	//	REFERENCENAMEPtr NameRecord;
	//	BaseRecordPtr ReferenceRecord;
	//};
//--------------------------------------------------------------------------------------------------------------
	class FormControl : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(FormControl)
	public:
		FormControl(CVbaFileStreamPtr stream)
		{
			load(stream);
		}
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);
//FormDataBlock
		_CP_OPT(OLE_COLOR) BackColor;
		_CP_OPT(OLE_COLOR) ForeColor;
		_CP_OPT(_UINT32) NextAvailableID;
		_CP_OPT(_BooleanProperties) BooleanProperties;
		_CP_OPT(unsigned char) BorderStyle;
		_CP_OPT(unsigned char) MousePointer;
		_CP_OPT(unsigned char) ScrollBars;
		_CP_OPT(_UINT32) GroupCnt;
		_CP_OPT(unsigned char) Cycle;
		_CP_OPT(unsigned char) SpecialEffect;
		_CP_OPT(OLE_COLOR) BorderColor;
		_CP_OPT(_UINT32) Zoom;
		_CP_OPT(unsigned char) PictureAlignment;
		_CP_OPT(unsigned char) PictureSizeMode;
		_CP_OPT(_UINT32) ShapeCookie;
		_CP_OPT(_UINT32) DrawBuffer;
// FormExtraDataBlock
		_CP_OPT(frmSize) DisplayedSize;
		_CP_OPT(frmSize) LogicalSize;
		_CP_OPT(fmPosition) ScrollPosition;

		std::wstring Caption;
// FormStreamData
		_CP_OPT(_GUID_) MouseIconGUID;
		_CP_OPT(_GUID_) FontGUID;
		_CP_OPT(_GUID_) PictureGUID;

		std::pair<boost::shared_array<unsigned char>, _UINT32> MouseIcon;
		BaseRecordPtr Font;
		std::pair<boost::shared_array<unsigned char>, _UINT32> Picture;
	};
	using FormControlPtr = std::shared_ptr<FormControl>;
//--------------------------------------------------------------------------------------------------------------
	class SiteClassInfo : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(SiteClassInfo)
	public:
		SiteClassInfo(CVbaFileStreamPtr stream);
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

//ClassInfoDataBlock

//ClassInfoExtraDataBlock
		_CP_OPT(_GUID_) guidClsID;
		_CP_OPT(_GUID_) guidDispEvent;
		_CP_OPT(_GUID_) guidDefaultProg;
	};
	using SiteClassInfoPtr = std::shared_ptr<SiteClassInfo>;
//--------------------------------------------------------------------------------------------------------------
	class FormObjectDepthTypeCount : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(FormObjectDepthTypeCount)
	public:
		FormObjectDepthTypeCount(CVbaFileStreamPtr stream);
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		unsigned char Depth = 0;
		unsigned char TypeOrCount = 0;
		bool fCount = false;

		_CP_OPT(unsigned char) OptionalType;
	};
	using FormObjectDepthTypeCountPtr = std::shared_ptr<FormObjectDepthTypeCount>;
//--------------------------------------------------------------------------------------------------------------
	class OleSiteConcreteControl : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(OleSiteConcreteControl)
	public:
		OleSiteConcreteControl(CVbaFileStreamPtr stream);
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

//SiteDataBlock
		_CP_OPT(_INT32) ID;
		_CP_OPT(_INT32) HelpContextID;
		_CP_OPT(SITE_FLAG) BitFlags;
		_CP_OPT(_UINT32) ObjectStreamSize;
		_CP_OPT(_INT16) TabIndex;
		_CP_OPT(_UINT16) ClsidCacheIndex;
		_CP_OPT(_UINT16) GroupID;
//SiteExtraDataBlock
		std::wstring Name;
		std::wstring Tag;
		_CP_OPT(fmPosition) SitePosition;
		std::wstring ControlTipText;
		std::wstring RuntimeLicKey;
		std::wstring ControlSource;
		std::wstring RowSource;

		ActiveXObjectPtr Object;
	};
	using OleSiteConcreteControlPtr = std::shared_ptr<OleSiteConcreteControl>;
//--------------------------------------------------------------------------------------------------------------
	class FormSiteData : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(FormSiteData)
	public:
		FormSiteData(CVbaFileStreamPtr stream);
		FormSiteData(CVbaFileStreamPtr stream, bool _bClassTableEnable);
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		std::vector<SiteClassInfoPtr> ClassTables;
		std::vector<FormObjectDepthTypeCountPtr> SiteDepthsAndTypes;
		std::vector<OleSiteConcreteControlPtr> Sites;
	private:
		bool bClassTableEnable = true;
	};
	using FormSiteDataPtr = std::shared_ptr<FormSiteData>;
//--------------------------------------------------------------------------------------------------------------
	class FormDesignExData : public BaseRecord
	{
		BASE_STRUCTURE_DEFINE_CLASS_NAME(FormDesignExData)
	public:
		FormDesignExData(CVbaFileStreamPtr stream);
		BaseRecordPtr clone();

		virtual void load(CVbaFileStreamPtr stream);

		_CP_OPT(DX_MODE) BitFlags;
		_CP_OPT(_UINT32) GridX;
		_CP_OPT(_UINT32) GridY;

		_CP_OPT(fmClickControlMode) ClickControlMode;
		_CP_OPT(fmClickControlMode) DblClickControlMode;
	};
	using FormDesignExDataPtr = std::shared_ptr<FormDesignExData>;
	
} // namespace VBA

