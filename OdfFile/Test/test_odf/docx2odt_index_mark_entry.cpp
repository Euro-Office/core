// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// A Word index entry (XE field) becomes an ODF alphabetical index mark. The entry used to lose its
// last character, an entry written right after the field start ("XE \"x\"" without a leading space)
// was lost, the required text:string-value was missing, and an entry with '&' made content.xml not
// well-formed. The mark now carries the entry as its main key and a blank string value, as
// LibreOffice writes it.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	// The value of the first attribute with the given name, as written in the XML text.
	std::wstring raw_attribute(const std::wstring& element, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t pos = element.find(key);
		if (pos == std::wstring::npos)
			return L"<missing>";
		const size_t start = pos + key.size();
		const size_t end = element.find(L'"', start);
		if (end == std::wstring::npos)
			return L"<missing>";
		return element.substr(start, end - start);
	}

	std::string narrow(const std::wstring& value)
	{
		return std::string(value.begin(), value.end());
	}

	// The start tags of every text:alphabetical-index-mark, in document order.
	std::vector<std::wstring> index_marks(const std::wstring& xml)
	{
		std::vector<std::wstring> marks;
		const std::wstring open = L"<text:alphabetical-index-mark ";
		size_t pos = xml.find(open);
		while (pos != std::wstring::npos)
		{
			const size_t end = xml.find(L'>', pos);
			if (end == std::wstring::npos)
				break;
			marks.push_back(xml.substr(pos, end - pos + 1));
			pos = xml.find(open, end);
		}
		return marks;
	}
} // namespace

// The fixture holds three entries: " XE \"R&D\" ", "XE \"keyboard\"" and " XE \"Research\" ".
TEST(DocxToOdtIndexMarkEntry, EntriesAreKeptWhole)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/index_mark_entry.docx");
	ASSERT_FALSE(dir.empty()) << "conversion failed";
	const std::wstring xml = read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty()) << "content.xml is missing";

	EXPECT_TRUE(is_well_formed(xml));

	const std::vector<std::wstring> marks = index_marks(xml);
	ASSERT_EQ(marks.size(), 3u);

	const std::wstring keys[] = {L"R&amp;D", L"keyboard", L"Research"};
	for (size_t i = 0; i < marks.size(); ++i)
	{
		EXPECT_EQ(raw_attribute(marks[i], L"text:key1"), keys[i]) << narrow(marks[i]);
		EXPECT_EQ(raw_attribute(marks[i], L"text:string-value"), L" ") << narrow(marks[i]);
	}
}

// The fixture holds three entries: " XE \"Main:Sub\" \\b " (a switch after a sub-entry), " XE Plain " (no quotes)
// and " XE \" \" " (a quoted blank, which must stay as written).
TEST(DocxToOdtIndexMarkEntry, SwitchesAndUnquotedEntries)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/index_mark_entry_forms.docx");
	ASSERT_FALSE(dir.empty()) << "conversion failed";
	const std::wstring xml = read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty()) << "content.xml is missing";

	EXPECT_TRUE(is_well_formed(xml));

	const std::vector<std::wstring> marks = index_marks(xml);
	ASSERT_EQ(marks.size(), 3u);

	const std::wstring keys[] = {L"Main:Sub", L"Plain", L" "};
	for (size_t i = 0; i < marks.size(); ++i)
	{
		EXPECT_EQ(raw_attribute(marks[i], L"text:key1"), keys[i]) << narrow(marks[i]);
		EXPECT_EQ(raw_attribute(marks[i], L"text:string-value"), L" ") << narrow(marks[i]);
	}
}
