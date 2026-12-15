/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// A page size written in EMU where w:pgSz expects twips (A4 landscape as 10692000 x 7560000)
// makes pages about 190 m wide, and the editor then shows no page at all. Opening the
// document (docx -> Editor.bin) caps each side at 118.9 cm, the largest size the editor's
// page size dialog accepts; sections with a normal size keep it.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{
	class PageSizeClamp : public ::testing::Test
	{
	public:
		static void SetUpTestSuite()
		{
			std::wstring workDir = GetWorkDir();
			std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"docx2bin" FILE_SEPARATOR_STR
								  L"page_size_in_emu.docx";
			std::wstring bin = workDir + FILE_SEPARATOR_STR + L"Editor.bin";
			std::wstring result = workDir + FILE_SEPARATOR_STR + L"result.docx";
			std::wstring openTempDir = workDir + FILE_SEPARATOR_STR + L"open";
			std::wstring saveTempDir = workDir + FILE_SEPARATOR_STR + L"save";
			NSDirectory::CreateDirectory(openTempDir);
			NSDirectory::CreateDirectory(saveTempDir);

			if (!NSFile::CFileBinary::Exists(source))
			{
				error = "missing input " + U_TO_UTF8(source);
				return;
			}
			int code = ConvertFile(CreateParamsFile(source, bin, openTempDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_WORD));
			if (code != 0)
			{
				error = "docx -> Editor.bin: x2t returned " + std::to_string(code);
				return;
			}
			code = ConvertFile(CreateParamsFile(bin, result, saveTempDir, AVS_OFFICESTUDIO_FILE_CANVAS_WORD,
												AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX));
			if (code != 0)
			{
				error = "Editor.bin -> docx: x2t returned " + std::to_string(code);
				return;
			}
			std::wstring resultDir = workDir + FILE_SEPARATOR_STR + L"result";
			if (!Unpack(result, resultDir, error))
				return;
			NSFile::CFileBinary::ReadAllTextUtf8A(resultDir + FILE_SEPARATOR_STR + L"word" + FILE_SEPARATOR_STR +
													  L"document.xml",
												  document);
		}

		void SetUp() override
		{
			ASSERT_TRUE(error.empty()) << error;
		}

		// w:w and w:h of every w:pgSz in the saved document, in document order.
		static std::vector<std::pair<std::string, std::string>> PageSizes()
		{
			std::vector<std::pair<std::string, std::string>> sizes;
			for (size_t pos = document.find("<w:pgSz "); std::string::npos != pos; pos = document.find("<w:pgSz ", pos + 1))
			{
				std::string tag = document.substr(pos, document.find('>', pos) + 1 - pos);
				sizes.emplace_back(XmlAttribute(tag, "w:w"), XmlAttribute(tag, "w:h"));
			}
			return sizes;
		}

		static std::string document;
		static std::string error;
	};

	std::string PageSizeClamp::document;
	std::string PageSizeClamp::error;

	TEST_F(PageSizeClamp, OversizedSectionIsCappedAndA4SectionIsKept)
	{
		std::vector<std::pair<std::string, std::string>> sizes = PageSizes();
		ASSERT_EQ(2u, sizes.size()) << document;
		EXPECT_EQ("11906", sizes[0].first);
		EXPECT_EQ("16838", sizes[0].second);
		EXPECT_EQ("67408", sizes[1].first);
		EXPECT_EQ("67408", sizes[1].second);
	}
}
