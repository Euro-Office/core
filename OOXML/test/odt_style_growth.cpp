/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Opens and saves an ODT the way an editing session does (ODT -> Editor.bin -> ODT), twice,
// and checks that the second session leaves the named styles of styles.xml as the first one
// wrote them (#607).
//
// lists.odt has two bulleted lists whose levels set the bullet's font, and a hyperlink. Every
// session used to add one more named text style per list level ("T1", "T2", ... again, the
// earlier ones kept under a new name) and one more copy of the default paragraph style
// ("DStyle_paragraph") and of "Internet link": a document edited often enough ended up with
// tens of thousands of styles and no longer opened.
// The style counters live as long as the process, so here the second session's "T<n>" go on
// from the first one's instead of starting at T1 again.
// Fixtures: ExampleFiles/odt2bin/make_fixture.py.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <map>
#include <sstream>
#include <string>

namespace
{
	// The named styles (<style:style> in <office:styles>) of a styles.xml, counted by family and
	// display name: an older copy gets another style:name but keeps its display name.
	std::map<std::string, int> NamedStyles(const std::string& stylesXml)
	{
		std::map<std::string, int> styles;
		size_t begin = stylesXml.find("<office:styles>");
		size_t end = stylesXml.find("</office:styles>");
		if (begin == std::string::npos || end == std::string::npos)
		{
			ADD_FAILURE() << "styles.xml has no <office:styles>";
			return styles;
		}
		for (size_t at = stylesXml.find("<style:style ", begin); at < end; at = stylesXml.find("<style:style ", at + 1))
		{
			std::string tag = stylesXml.substr(at, stylesXml.find('>', at) + 1 - at);
			std::string name = XmlAttribute(tag, "style:display-name");
			if (name.empty())
				name = XmlAttribute(tag, "style:name");
			++styles[XmlAttribute(tag, "style:family") + " \"" + name + "\""];
		}
		return styles;
	}

	int Total(const std::map<std::string, int>& styles)
	{
		int total = 0;
		for (const auto& style : styles)
			total += style.second;
		return total;
	}

	// The styles `after` has more of than `before`, as "family "name": before -> after" lines.
	std::string Added(const std::map<std::string, int>& before, const std::map<std::string, int>& after)
	{
		std::ostringstream added;
		for (const auto& style : after)
		{
			auto old = before.find(style.first);
			int count = old == before.end() ? 0 : old->second;
			if (style.second > count)
				added << "  " << style.first << ": " << count << " -> " << style.second << "\n";
		}
		return added.str();
	}

	const std::wstring kLists = L"ExampleFiles" FILE_SEPARATOR_STR L"odt2bin" FILE_SEPARATOR_STR L"lists.odt";

	class OdtStyleGrowth : public ::testing::Test
	{
	protected:
		// One editing session: opens `odt` (ODT -> Editor.bin) and saves it as a new ODT (Editor.bin -> ODT).
		// Returns the new styles.xml, or "" with a test failure.
		// Each step gets its own temp dir, so no step sees the parts another one unpacked.
		std::string Session(const std::wstring& odt, std::wstring& saved)
		{
			std::string error;
			std::wstring bin = GetWorkDir() + FILE_SEPARATOR_STR L"Editor.bin";
			saved = GetWorkDir() + FILE_SEPARATOR_STR L"result.odt";
			std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR L"result";
			if (!ConvertTo(odt, bin, GetWorkDir(), error) || !ConvertTo(bin, saved, GetWorkDir(), error)
				|| !Unpack(saved, dir, error))
			{
				ADD_FAILURE() << error;
				return "";
			}
			std::string styles = ReadFileBytes(dir + FILE_SEPARATOR_STR L"styles.xml");
			EXPECT_FALSE(styles.empty()) << "styles.xml is missing from " << U_TO_UTF8(saved);
			return styles;
		}
	};
}

TEST_F(OdtStyleGrowth, SecondSessionAddsNoNamedStyles)
{
	std::wstring first, second;
	std::string firstStyles = Session(kLists, first);
	ASSERT_FALSE(HasFailure());
	// Without its lists the document would not show #607 and the test would check nothing.
	ASSERT_NE(firstStyles.find("<text:list-level-style-bullet"), std::string::npos) << "the lists of the fixture were lost";
	std::map<std::string, int> afterFirst = NamedStyles(firstStyles);

	std::string secondStyles = Session(first, second);
	ASSERT_FALSE(HasFailure());
	std::map<std::string, int> afterSecond = NamedStyles(secondStyles);

	EXPECT_EQ(Total(afterSecond), Total(afterFirst))
		<< "the second session added named styles:\n" << Added(afterFirst, afterSecond);
}

// The text style of a list level gives its bullet the font, colour, size... of the level. LibreOffice looks for it
// only among the named styles: as an automatic style, the bullet keeps only its font.
TEST_F(OdtStyleGrowth, ListLevelTextStyleIsNamed)
{
	std::wstring saved;
	std::string styles = Session(kLists, saved);
	ASSERT_FALSE(HasFailure());
	size_t level = styles.find("<text:list-level-style-bullet");
	ASSERT_NE(level, std::string::npos) << "the lists of the fixture were lost";
	std::string name = XmlAttribute(styles.substr(level, styles.find('>', level) + 1 - level), "text:style-name");
	ASSERT_FALSE(name.empty()) << "the list level has no text style";

	EXPECT_EQ(NamedStyles(styles).count("text \"" + name + "\""), 1u) << "the list level's text style " << name << " is not a named style";
}
