/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// docx -> Editor.bin -> docx with a VML horizontal rule (o:hr="t"). The o:hralign
// value is written back as an attribute and must stay XML escaped.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>

TEST(VmlHorizontalRule, AlignAttributeIsEscaped)
{
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(L"ExampleFiles" FILE_SEPARATOR_STR L"docx2odt" FILE_SEPARATOR_STR L"vml_margin.docx",
							 L"word/document.xml", "<v:rect [^>]*/>",
							 "<v:rect id=\"hr1\" style=\"width:0;height:1.5pt\" o:hr=\"t\" o:hrstd=\"t\" "
							 "o:hralign=\"a&quot;b&amp;c&lt;d\" fillcolor=\"#a0a0a0\" stroked=\"f\"/>",
							 source));

	std::wstring workDir = GetWorkDir();
	std::wstring bin = workDir + FILE_SEPARATOR_STR + L"Editor.bin";
	std::wstring result = workDir + FILE_SEPARATOR_STR + L"result.docx";
	std::wstring openTempDir = workDir + FILE_SEPARATOR_STR + L"open";
	std::wstring saveTempDir = workDir + FILE_SEPARATOR_STR + L"save";
	NSDirectory::CreateDirectory(openTempDir);
	NSDirectory::CreateDirectory(saveTempDir);

	ASSERT_EQ(0, ConvertFile(CreateParamsFile(source, bin, openTempDir, AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX,
											  AVS_OFFICESTUDIO_FILE_CANVAS_WORD)));
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, result, saveTempDir, AVS_OFFICESTUDIO_FILE_CANVAS_WORD,
											  AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX)));

	std::string error;
	std::wstring resultDir = workDir + FILE_SEPARATOR_STR + L"result";
	ASSERT_TRUE(Unpack(result, resultDir, error)) << error;
	std::string document;
	NSFile::CFileBinary::ReadAllTextUtf8A(resultDir + FILE_SEPARATOR_STR + L"word" + FILE_SEPARATOR_STR + L"document.xml",
										  document);

	ASSERT_EQ("t", XmlAttribute(document, "o:hr")) << "the horizontal rule is lost\n" << document;
	EXPECT_EQ("a&quot;b&amp;c&lt;d", XmlAttribute(document, "o:hralign")) << document;
}
