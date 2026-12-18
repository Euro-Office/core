/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST(DocxTableDirection, PreservesExplicitLtrOnRtlTableStyle)
{
	const std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"docx" FILE_SEPARATOR_STR L"table_direction.docx";
	const std::wstring work = GetWorkDir();
	const std::wstring binary = work + FILE_SEPARATOR_STR L"Editor.bin";
	const std::wstring result = work + FILE_SEPARATOR_STR L"result.docx";
	const std::wstring openTemp = work + FILE_SEPARATOR_STR L"open";
	const std::wstring saveTemp = work + FILE_SEPARATOR_STR L"save";
	NSDirectory::CreateDirectory(openTemp);
	NSDirectory::CreateDirectory(saveTemp);

	ASSERT_EQ(0, ConvertFile(CreateParamsFile(source, binary, openTemp, 0, AVS_OFFICESTUDIO_FILE_CANVAS_WORD)));
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(binary, result, saveTemp, AVS_OFFICESTUDIO_FILE_CANVAS_WORD,
	                                         AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX)));

	const std::wstring unpacked = work + FILE_SEPARATOR_STR L"result";
	std::string error;
	ASSERT_TRUE(Unpack(result, unpacked, error)) << error;
	const auto word = std::filesystem::path(unpacked) / "word";
	std::ifstream document(word / "document.xml", std::ios::binary);
	std::ifstream styles(word / "styles.xml", std::ios::binary);
	ASSERT_TRUE(document);
	ASSERT_TRUE(styles);
	const std::string documentXml{std::istreambuf_iterator<char>(document), {}};
	const std::string stylesXml{std::istreambuf_iterator<char>(styles), {}};
	EXPECT_NE(stylesXml.find("<w:bidiVisual/>"), std::string::npos);
	EXPECT_NE(documentXml.find("<w:bidiVisual/>"), std::string::npos);
	EXPECT_NE(documentXml.find("<w:bidiVisual w:val=\"0\"/>"), std::string::npos);
}
