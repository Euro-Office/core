/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// docx -> Editor.bin -> docx. w:latentStyles tells which built-in styles that
// are not in the file are hidden. It must get to the editor and back: before,
// it was not in Editor.bin, and every saved file got the same fixed list.
//
// The fixture hides all built-in styles but Normal. It has neither w:count nor
// w:defUIPriority, and one exception has a name that must be escaped.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
	// w:latentStyles in word/styles.xml after the round trip, or "" with a test failure
	std::string RoundTrip(const std::wstring& fixture)
	{
		std::wstring workDir = GetWorkDir();
		std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"docx" FILE_SEPARATOR_STR + fixture;
		std::wstring bin = workDir + FILE_SEPARATOR_STR + L"Editor.bin";
		std::wstring result = workDir + FILE_SEPARATOR_STR + L"result.docx";
		std::wstring resultDir = workDir + FILE_SEPARATOR_STR + L"result";

		// One x2t temp dir per step: x2t does not clean a temp dir it is given.
		std::wstring openTempDir = workDir + FILE_SEPARATOR_STR + L"open";
		std::wstring saveTempDir = workDir + FILE_SEPARATOR_STR + L"save";
		NSDirectory::CreateDirectory(openTempDir);
		NSDirectory::CreateDirectory(saveTempDir);

		EXPECT_TRUE(NSFile::CFileBinary::Exists(source)) << "missing input " << U_TO_UTF8(source);
		EXPECT_EQ(ConvertFile(CreateParamsFile(source, bin, openTempDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_WORD)), 0)
			<< "docx -> Editor.bin failed";
		EXPECT_EQ(ConvertFile(CreateParamsFile(bin, result, saveTempDir, AVS_OFFICESTUDIO_FILE_CANVAS_WORD,
											   AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX)), 0)
			<< "Editor.bin -> docx failed";

		std::string error;
		EXPECT_TRUE(Unpack(result, resultDir, error)) << error;

		std::string styles = ReadFileBytes(resultDir + FILE_SEPARATOR_STR + L"word" + FILE_SEPARATOR_STR + L"styles.xml");
		size_t start = styles.find("<w:latentStyles");
		size_t end = styles.find("</w:latentStyles>");
		if (start == std::string::npos || end == std::string::npos)
		{
			ADD_FAILURE() << "no w:latentStyles in the saved word/styles.xml";
			return "";
		}
		EXPECT_EQ(styles.find("<w:latentStyles", start + 1), std::string::npos) << "w:latentStyles is written twice";
		return styles.substr(start, end - start);
	}

	// The start tag of the exception for `name`, or ""
	std::string Exception(const std::string& latentStyles, const std::string& name)
	{
		size_t at = latentStyles.find(" w:name=\"" + name + "\"");
		if (at == std::string::npos)
			return "";
		size_t start = latentStyles.rfind('<', at);
		return latentStyles.substr(start, latentStyles.find('>', start) - start);
	}
}

TEST(DocxLatentStyles, TheListOfTheDocumentIsKept)
{
	std::string latentStyles = RoundTrip(L"latent_styles.docx");
	std::string tag = latentStyles.substr(0, latentStyles.find('>'));

	EXPECT_EQ(XmlAttribute(tag, "w:defSemiHidden"), "true");
	EXPECT_EQ(XmlAttribute(tag, "w:defUnhideWhenUsed"), "false");
	EXPECT_EQ(XmlAttribute(tag, "w:defQFormat"), "false");
	EXPECT_EQ(XmlAttribute(tag, "w:defLockedState"), "false");
	EXPECT_EQ(XmlAttribute(tag, "w:defUIPriority"), "99") << "the default of a missing attribute";
	EXPECT_EQ(tag.find("w:count"), std::string::npos) << "the document had no count";

	std::string normal = Exception(latentStyles, "Normal");
	EXPECT_EQ(XmlAttribute(normal, "w:semiHidden"), "false");
	EXPECT_EQ(XmlAttribute(normal, "w:uiPriority"), "0");
	EXPECT_EQ(XmlAttribute(normal, "w:qFormat"), "true");
	EXPECT_EQ(normal.find("w:unhideWhenUsed"), std::string::npos) << "what the exception leaves out must stay out";

	std::string heading = Exception(latentStyles, "heading 1");
	EXPECT_EQ(XmlAttribute(heading, "w:locked"), "true");
	EXPECT_EQ(XmlAttribute(heading, "w:uiPriority"), "9");
	EXPECT_EQ(heading.find("w:semiHidden"), std::string::npos);

	std::string escaped = Exception(latentStyles, "Notes &amp; more");
	EXPECT_EQ(XmlAttribute(escaped, "w:unhideWhenUsed"), "true") << "an exception with an escaped name";

	EXPECT_EQ(Exception(latentStyles, "Title"), "") << "the fixed list must not be written";
}

TEST(DocxLatentStyles, ADocumentWithoutItGetsTheFixedList)
{
	std::string latentStyles = RoundTrip(L"vml_textbox_tracked_changes.docx");
	EXPECT_EQ(XmlAttribute(latentStyles, "w:count"), "267");
	EXPECT_EQ(XmlAttribute(Exception(latentStyles, "Title"), "w:qFormat"), "1");
}
