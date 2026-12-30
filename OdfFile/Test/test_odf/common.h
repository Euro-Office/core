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

#include "gtest/gtest.h"

#include "Reader/Converter/pptx_conversion_context.h"
#include "Reader/Format/odf_document.h"

#include "Writer/Converter/Oox2OdfConverter.h"
#include "Writer/Format/odp_conversion_context.h"
#include "Writer/Format/anim_elements.h"
#include "Writer/Format/draw_page.h"

#include <boost/shared_ptr.hpp>
#include <string>
#include <vector>

#include "DesktopEditor/common/Types.h"

HRESULT convert_single(std::wstring srcFileName);

// Result of the TestEnv conversion run by ODT2DOCX_ConversionEnvironment::
// SetUp() before any test executes.
HRESULT GetTestEnvConvertResult();

// Conversion helpers for tests that check one XML part of the converted
// package. Fixture paths are working-dir-relative ("ExampleFiles/x.odt").
// The returned directories are removed by the global environment's
// TearDown(), so tests do not clean up after them.

// ODF (.odt/.ods/.odp, packed or flat) -> unpacked OOXML directory, via
// ConvertODF2OOXml(). Returns the directory, or an empty string on failure.
std::wstring convert_odf_to_ooxml_dir(const std::wstring& srcFileName);

// OOXML (.docx/.xlsx/.pptx, or a flat Word 2003 XML document) -> unpacked ODF directory, via
// Oox2Odf::Converter::convert() + write(), the calls x2t makes. Returns the
// directory, or an empty string on failure.
std::wstring convert_ooxml_to_odf_dir(const std::wstring& srcFileName);

// One part of an unpacked package ("word/document.xml", "content.xml", ...),
// decoded from UTF-8. Empty if the part does not exist.
std::wstring read_part(const std::wstring& packageDir, const std::wstring& partName);

// True if the text is a well-formed XML document.
bool is_well_formed(const std::wstring& xml);

// Paths of the .xml and .rels parts under packageDir (recursively) that are
// not well-formed. convert_odf_to_ooxml_dir() and convert_ooxml_to_odf_dir()
// fail the running test for each of them.
std::vector<std::wstring> malformed_xml_parts(const std::wstring& packageDir);

// The bytes of one file of a converted package, empty if it has none
std::string read_package_file(const std::wstring& package, const std::wstring& path);

// Number format lookups for one cell ("A1") of a converted XLSX: sheetXml is the
// text of xl/worksheets/sheetN.xml, stylesXml the text of xl/styles.xml.

// The numFmtId of a cell: its s attribute -> the xf in cellXfs ("0" when the
// cell or its xf has none; "<no cellXfs>" or "<no xf>" when styles.xml lacks it).
std::wstring xlsx_cell_numfmt_id(const std::wstring& sheetXml, const std::wstring& stylesXml, const std::wstring& ref);

// The format of a cell: its numFmtId -> formatCode ("General" for 0,
// "built-in <id>" for an id without a numFmt).
std::wstring xlsx_cell_format(const std::wstring& sheetXml, const std::wstring& stylesXml, const std::wstring& ref);

// Whether a cell is written as a number (no t attribute or t="n"), so that its
// number format applies.
bool xlsx_is_number_cell(const std::wstring& sheetXml, const std::wstring& ref);

#define CH_DIR(x) FILE_SEPARATOR_STR + _T(x)

boost::shared_ptr<cpdoccore::odf_reader::odf_document> ReadOdfDocument(const std::wstring& from, const std::wstring& temp, const std::wstring& tempUnpackedOdf);
boost::shared_ptr<cpdoccore::oox::pptx_conversion_context> Convert(boost::shared_ptr<cpdoccore::odf_reader::odf_document> inputOdf, cpdoccore::oox::package::pptx_document* outputPptx);

class ODP2OOX_AnimationEnvironment : public ::testing::Environment
{
public:
	ODP2OOX_AnimationEnvironment(const std::wstring& exampleFilename, boost::shared_ptr<cpdoccore::odf_reader::odf_document>* doc, boost::shared_ptr<cpdoccore::oox::pptx_conversion_context>* context);
	~ODP2OOX_AnimationEnvironment();

	void SetUp() override;
	void TearDown() override;

private:
	std::wstring sExampleFilename;
	std::wstring sFrom;
	std::wstring sTemp;
	std::wstring sTempUnpackedOdf;

	boost::shared_ptr<cpdoccore::odf_reader::odf_document>* mDocument;
	boost::shared_ptr<cpdoccore::oox::pptx_conversion_context>* mContext;
	boost::shared_ptr<cpdoccore::oox::package::pptx_document> mOutput;
};

class OOX2ODP_AnimationEnvironment : public testing::Environment
{
public:
	OOX2ODP_AnimationEnvironment(const std::wstring& exampleFilename, 
		boost::shared_ptr<Oox2Odf::Converter>* converter,
		cpdoccore::odf_writer::odp_conversion_context** context);

	void SetUp() override;
	void TearDown() override;

private:
	std::wstring mExampleFilename;
	std::wstring mFrom;
	std::wstring mTemp;
	std::wstring mTempUnpackedOox;

	boost::shared_ptr<Oox2Odf::Converter>* mConverter;
	cpdoccore::odf_writer::odp_conversion_context** mContext;
};

class OOX2ODP_AnimationTest : public testing::Test 
{
public:
	const cpdoccore::odf_writer::anim_par* GetTimingRoot();
	const cpdoccore::odf_writer::anim_seq* GetMainSequence();
	const cpdoccore::odf_writer::anim_par* GetMainSequenceParByIndex(size_t index);
	const cpdoccore::odf_writer::anim_par* GetInnerPar(const cpdoccore::odf_writer::anim_par* par);
	const cpdoccore::odf_writer::anim_par* GetInnermostPar(const cpdoccore::odf_writer::anim_par* par);

	const cpdoccore::odf_writer::odp_conversion_context* GetContext() const;

	template<typename T>
	const T* GetAnimationBehaviourByIndex(const cpdoccore::odf_writer::anim_par* par, size_t index)
	{
		using namespace cpdoccore::odf_writer;

		if (!par)
			return nullptr;

		if (par->content_.size() <= index)
			return nullptr;

		T* behaviour = dynamic_cast<T*>(par->content_[index].get());
		if (!behaviour)
			return nullptr;

		return behaviour;
	}

protected:
	const Oox2Odf::Converter* mConverter;
	cpdoccore::odf_writer::odp_conversion_context* mContext;
};

class ODT2DOCX_ConversionEnvironment : public testing::Environment
{
public:
	ODT2DOCX_ConversionEnvironment(const std::wstring& filename);

	virtual void SetUp() override;
	virtual void TearDown() override;

private:
	std::wstring mFilename;

};
