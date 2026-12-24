/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// docx -> Editor.bin -> docx. A picture in a Word document must be written with
// pic:nvPicPr holding only pic:cNvPr and pic:cNvPicPr, as the DrawingML picture
// schema (CT_PictureNonVisual) allows. x2t used to add an empty pic:nvPr there
// (nvPr belongs to p:nvPicPr of presentations only), and strict readers such as
// memoQ refused every such file.
//
// The fixture is a minimal made-up document with one inline picture.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
	class DocxPictureNoNvPr : public ::testing::Test
	{
	public:
		static void SetUpTestSuite()
		{
			std::wstring workDir = GetWorkDir();
			std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"docx2bin" FILE_SEPARATOR_STR L"picture_nvpr.docx";
			std::wstring bin = workDir + FILE_SEPARATOR_STR + L"Editor.bin";
			std::wstring result = workDir + FILE_SEPARATOR_STR + L"result.docx";

			// One x2t temp dir per step: x2t does not clean a temp dir it is given.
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

			std::ifstream file(std::filesystem::path(resultDir + FILE_SEPARATOR_STR + L"word" + FILE_SEPARATOR_STR + L"document.xml"),
							   std::ios::binary);
			if (!file)
			{
				error = "word/document.xml is missing in the result";
				return;
			}
			document.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		}

		void SetUp() override
		{
			ASSERT_TRUE(error.empty()) << error;
		}

		static bool Contains(const char* text)
		{
			return document.find(text) != std::string::npos;
		}

		static std::string document; // word/document.xml of the round-tripped file
		static std::string error;
	};

	std::string DocxPictureNoNvPr::document;
	std::string DocxPictureNoNvPr::error;
}

// Control: the picture itself survives the round trip.
TEST_F(DocxPictureNoNvPr, PictureIsKept)
{
	EXPECT_TRUE(Contains("<pic:pic")) << "the picture is lost";
	EXPECT_TRUE(Contains("<pic:nvPicPr")) << "the picture has no pic:nvPicPr";
	EXPECT_TRUE(Contains("<pic:cNvPr")) << "the picture has no pic:cNvPr";
	EXPECT_TRUE(Contains("<pic:cNvPicPr")) << "the picture has no pic:cNvPicPr";
	EXPECT_TRUE(Contains("r:embed=")) << "the picture lost its image reference";
}

TEST_F(DocxPictureNoNvPr, NoNvPrInPicture)
{
	EXPECT_FALSE(Contains("<pic:nvPr")) << "pic:nvPr is not allowed in pic:nvPicPr of a docx";
}
