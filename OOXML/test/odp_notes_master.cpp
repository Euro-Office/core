/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Saves an ODP with speaker notes from Editor.bin (ODP -> Editor.bin -> PPTX/ODP), as the
// editor does on open and save.
//
// notes-bareframe.odp has notes slides but no notes master (its <style:master-page> has no
// <presentation:notes>; Calligra Stage writes such files), so its Editor.bin has notes but no
// notes master and no notes master theme. The PPTX writer used to take that theme from an
// empty list and crashed. notesmaster-bareframe.odp is the same with a notes master.
// Fixtures: ExampleFiles/odp2bin/make_fixture.py.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
	std::string ReadText(const std::wstring& path)
	{
		std::string text;
		NSFile::CFileBinary::ReadAllTextUtf8A(path, text);
		return text;
	}

	// The tag starting at the first `open` in `xml`, up to its '>', or "".
	std::string Tag(const std::string& xml, const std::string& open)
	{
		size_t begin = xml.find(open);
		if (begin == std::string::npos)
			return "";
		size_t end = xml.find('>', begin);
		return end == std::string::npos ? "" : xml.substr(begin, end + 1 - begin);
	}

	// The Target of the first relationship of the given type in a .rels part, or "".
	std::string RelTargetByType(const std::string& rels, const std::string& type)
	{
		size_t at = rels.find("Type=\"" + type + "\"");
		if (at == std::string::npos)
			return "";
		size_t begin = rels.rfind("<Relationship ", at);
		return XmlAttribute(rels.substr(begin, rels.find('>', at) + 1 - begin), "Target");
	}

	const std::string kThemeRel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme";
	const std::string kNotesMasterRel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/notesMaster";

	class OdpNotesMaster : public ::testing::TestWithParam<const wchar_t*>
	{
	protected:
		void SetUp() override
		{
			std::wstring source = std::wstring(L"ExampleFiles" FILE_SEPARATOR_STR L"odp2bin" FILE_SEPARATOR_STR) + GetParam() + L".odp";
			bin = GetWorkDir() + FILE_SEPARATOR_STR L"Editor.bin";
			// Each step gets its own temp dir, so no step sees the parts another one unpacked.
			ASSERT_TRUE(ConvertTo(source, bin, GetWorkDir(), error)) << error;
			ASSERT_EQ(ReadText(bin).compare(0, 4, "PPTY"), 0) << "not a presentation Editor.bin";
		}

		std::wstring bin;
		std::string error;
	};
}

TEST_P(OdpNotesMaster, SavesPptxWithNotesMaster)
{
	std::wstring pptx = GetWorkDir() + FILE_SEPARATOR_STR L"result.pptx";
	std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR L"result";
	ASSERT_TRUE(ConvertTo(bin, pptx, GetWorkDir(), error)) << error;
	ASSERT_TRUE(Unpack(pptx, dir, error)) << error;

	auto part = [&dir](const std::wstring& path) { return ReadText(dir + FILE_SEPARATOR_STR + path); };
	const std::wstring ppt = L"ppt" FILE_SEPARATOR_STR;

	// The notes slide, with its text, uses the notes master.
	std::string notes = part(ppt + L"notesSlides" FILE_SEPARATOR_STR L"notesSlide1.xml");
	ASSERT_FALSE(notes.empty()) << "ppt/notesSlides/notesSlide1.xml is missing";
	EXPECT_NE(notes.find(">Note<"), std::string::npos) << notes;
	std::string notesRels = part(ppt + L"notesSlides" FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR L"notesSlide1.xml.rels");
	EXPECT_EQ(RelTargetByType(notesRels, kNotesMasterRel), "../notesMasters/notesMaster1.xml") << notesRels;

	// The notes master exists and presentation.xml lists it.
	std::string master = part(ppt + L"notesMasters" FILE_SEPARATOR_STR L"notesMaster1.xml");
	ASSERT_FALSE(master.empty()) << "ppt/notesMasters/notesMaster1.xml is missing";
	EXPECT_NE(master.find("<p:notesMaster"), std::string::npos) << master;

	std::string presentation = part(ppt + L"presentation.xml");
	std::string masterId = Tag(presentation, "<p:notesMasterId ");
	ASSERT_FALSE(masterId.empty()) << presentation;
	std::string presentationRels = part(ppt + L"_rels" FILE_SEPARATOR_STR L"presentation.xml.rels");
	EXPECT_EQ(RelTarget(presentationRels, XmlAttribute(masterId, "r:id")), "notesMasters/notesMaster1.xml") << presentationRels;

	// Its theme is a part of the package, with a content type.
	std::string masterRels = part(ppt + L"notesMasters" FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR L"notesMaster1.xml.rels");
	std::string theme = RelTargetByType(masterRels, kThemeRel);
	ASSERT_EQ(theme.rfind("../theme/theme", 0), 0u) << masterRels;
	std::string themeName = theme.substr(std::string("../theme/").size());
	std::string themeXml = part(ppt + L"theme" FILE_SEPARATOR_STR + UTF8_TO_U(themeName));
	EXPECT_NE(themeXml.find("<a:theme"), std::string::npos) << "ppt/theme/" << themeName << " is missing";

	std::string types = part(L"[Content_Types].xml");
	EXPECT_NE(types.find("PartName=\"/ppt/theme/" + themeName + "\""), std::string::npos) << types;
	EXPECT_NE(types.find("PartName=\"/ppt/notesMasters/notesMaster1.xml\""), std::string::npos) << types;
	EXPECT_NE(types.find("PartName=\"/ppt/notesSlides/notesSlide1.xml\""), std::string::npos) << types;
}

// Saving as ODP goes through PPTX too.
TEST_P(OdpNotesMaster, SavesOdp)
{
	std::wstring odp = GetWorkDir() + FILE_SEPARATOR_STR L"result.odp";
	std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR L"result";
	ASSERT_TRUE(ConvertTo(bin, odp, GetWorkDir(), error)) << error;
	ASSERT_TRUE(Unpack(odp, dir, error)) << error;

	std::string content = ReadText(dir + FILE_SEPARATOR_STR L"content.xml");
	EXPECT_NE(content.find("<presentation:notes"), std::string::npos) << content;
	EXPECT_NE(content.find(">Note<"), std::string::npos) << content;
}

INSTANTIATE_TEST_SUITE_P(Fixtures, OdpNotesMaster, ::testing::Values(L"notes-bareframe", L"notesmaster-bareframe"),
	[](const ::testing::TestParamInfo<const wchar_t*>& info)
	{
		std::string name;
		for (const wchar_t* c = info.param; *c; ++c)
			name += *c == L'-' ? '_' : static_cast<char>(*c);
		return name;
	});
