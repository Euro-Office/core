/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// docx -> Editor.bin -> docx. The wrapcoords attribute of a VML shape is its
// wrap polygon for tight and through wrapping. Word separates the values with
// spaces, and so does x2t when it saves a VML shape; x2t's DOC reader uses
// commas, and the example in ECMA-376 has both. The drawing converter must read
// all three: without the polygon, the text goes under the picture.
//
// The fixture has the same picture and the same polygon three times: with
// spaces, with commas and with both.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{
	// The wrap polygons of a document part, each as "x,y x,y ...".
	std::vector<std::string> WrapPolygons(const std::string& document)
	{
		std::vector<std::string> polygons;
		size_t begin = document.find("<wp:wrapPolygon");
		while (begin != std::string::npos)
		{
			size_t end = document.find("</wp:wrapPolygon>", begin);
			std::string polygon;
			for (size_t point = document.find("<wp:", begin + 1); point < end; point = document.find("<wp:", point + 1))
			{
				if (!polygon.empty())
					polygon += " ";
				polygon += XmlAttribute(document, "x", point) + "," + XmlAttribute(document, "y", point);
			}
			polygons.push_back(polygon);
			begin = document.find("<wp:wrapPolygon", end);
		}
		return polygons;
	}

	TEST(VmlWrapPolygon, IsReadWithSpacesAndCommas)
	{
		std::wstring workDir = GetWorkDir();
		std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"docx" FILE_SEPARATOR_STR L"vml_wrap_polygon.docx";
		std::wstring bin = workDir + FILE_SEPARATOR_STR + L"Editor.bin";
		std::wstring result = workDir + FILE_SEPARATOR_STR + L"result.docx";

		// One x2t temp dir per step: x2t does not clean a temp dir it is given.
		std::wstring openTempDir = workDir + FILE_SEPARATOR_STR + L"open";
		std::wstring saveTempDir = workDir + FILE_SEPARATOR_STR + L"save";
		NSDirectory::CreateDirectory(openTempDir);
		NSDirectory::CreateDirectory(saveTempDir);

		ASSERT_EQ(0, ConvertFile(CreateParamsFile(source, bin, openTempDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_WORD)));
		ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, result, saveTempDir, AVS_OFFICESTUDIO_FILE_CANVAS_WORD,
												  AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX)));

		std::wstring resultDir = workDir + FILE_SEPARATOR_STR + L"result";
		std::string error;
		ASSERT_TRUE(Unpack(result, resultDir, error)) << error;
		std::string document = ReadFileBytes(resultDir + FILE_SEPARATOR_STR + L"word" + FILE_SEPARATOR_STR + L"document.xml");

		std::string polygon = "-50,0 -50,21555 21600,21555 21600,0 -50,0";
		EXPECT_EQ(std::vector<std::string>(3, polygon), WrapPolygons(document));
	}
}
