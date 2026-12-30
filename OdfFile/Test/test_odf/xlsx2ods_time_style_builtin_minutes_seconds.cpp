// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: the built-in number format 47 (mm:ss.0) must become a time style with minutes and seconds. It was
// read as "mmss.0", one run of letters, so the time style held only the minutes and the text ".0": 1 minute
// 15.5 seconds showed as "1.0".

#include "gtest/gtest.h"

#include "common.h"

#include <map>
#include <string>
#include <vector>

namespace
{
	// Every element of the given kind (e.g. L"time-style") in the part, from its start tag to its end tag.
	std::vector<std::wstring> data_styles(const std::wstring& xml, const std::wstring& kind)
	{
		std::vector<std::wstring> styles;
		const std::wstring start = L"<number:" + kind + L" ";
		const std::wstring stop = L"</number:" + kind + L">";
		size_t pos = 0;
		while ((pos = xml.find(start, pos)) != std::wstring::npos)
		{
			const size_t end = xml.find(stop, pos);
			if (end == std::wstring::npos)
				break;
			styles.push_back(xml.substr(pos, end - pos));
			pos = end;
		}
		return styles;
	}

	// The time fields of a data style in order, e.g. "minutes seconds".
	std::string fields(const std::wstring& style)
	{
		static const std::vector<std::wstring> names = {L"hours", L"minutes", L"seconds"};
		std::string result;
		for (size_t pos = style.find(L"<number:", 1); pos != std::wstring::npos; pos = style.find(L"<number:", pos + 1))
		{
			const size_t name_end = style.find_first_of(L" />", pos + 8);
			const std::wstring name = style.substr(pos + 8, name_end - pos - 8);
			for (const std::wstring& n : names)
			{
				if (n == name)
				{
					result += (result.empty() ? "" : " ") + std::string(name.begin(), name.end());
					break;
				}
			}
		}
		return result;
	}
}

TEST(XlsxToOds, TimeStyleBuiltinMinutesSeconds)
{
	// A1 1 minute 15.5 seconds under built-in 47 (mm:ss.0), A2 the same value under built-in 45 (mm:ss)
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_style_builtin_minutes_seconds.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	std::map<std::string, int> times;
	for (const std::wstring part : {L"styles.xml", L"content.xml"})
	{
		const std::wstring xml = read_part(dir, part);
		for (const std::wstring& style : data_styles(xml, L"time-style"))
			++times[fields(style)];
	}
	std::string all;
	for (const auto& f : times)
		all += "\n  time: " + f.first + " x" + std::to_string(f.second);

	// A1 and A2: minutes and seconds; no time style with the minutes alone
	EXPECT_EQ(times["minutes seconds"], 2) << all;
	EXPECT_EQ(times["minutes"], 0) << all;
}
