/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Short cell records in an xlsb file: record types 12 to 18 (not documented in MS-XLSB; SheetJS names them
// BrtShortBlank .. BrtShortIsst, LibreOffice reads them as its MULTCELL records) are the cell records 1 to 7 without
// the column; the cell is the one after the previous cell of the row. The SheetJS library writes every cell that
// directly follows another one like that.
// Reading such a file stopped at the first short record: the rest of the row and every later row were lost, in
// xlsb -> xlsx and when opening the file in the editor.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <regex>
#include <string>
#include <vector>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheet = L"xl/worksheets/sheet1.xml";
	const std::wstring kSheetBin = L"xl/worksheets/sheet1.bin";

	// Every cell kind in row 1 (G1 is the shared string "qwerty" of simple1.xlsx; H1 and I1 are blank, so I1 is folded
	// into H1 while reading and J1 must still land in column J). C2 follows a gap and keeps its column.
	const std::string kCells = "<sheetData>"
							   "<row r=\"1\">"
							   "<c r=\"A1\" t=\"inlineStr\"><is><t>alpha</t></is></c>"
							   "<c r=\"B1\" t=\"str\"><v>beta</v></c>"
							   "<c r=\"C1\"><v>7</v></c>"
							   "<c r=\"D1\"><v>2.5</v></c>"
							   "<c r=\"E1\" t=\"b\"><v>1</v></c>"
							   "<c r=\"F1\" t=\"e\"><v>#N/A</v></c>"
							   "<c r=\"G1\" t=\"s\"><v>0</v></c>"
							   "<c r=\"H1\" s=\"0\"/>"
							   "<c r=\"I1\" s=\"0\"/>"
							   "<c r=\"J1\"><v>9</v></c>"
							   "</row>"
							   "<row r=\"2\">"
							   "<c r=\"A2\" t=\"str\"><v>gamma</v></c>"
							   "<c r=\"C2\"><v>3</v></c>"
							   "<c r=\"D2\" t=\"inlineStr\"><is><t>delta</t></is></c>"
							   "</row>"
							   "<row r=\"3\"><c r=\"B3\"><v>7.25</v></c></row>"
							   "</sheetData>";

	struct Record
	{
		int type = 0;
		std::string data;
	};

	// The records of an xlsb record stream (MS-XLSB 2.1.4: 7-bit variable-length type and size).
	std::vector<Record> Records(const std::string& bin)
	{
		std::vector<Record> records;
		size_t at = 0;
		while (at < bin.size())
		{
			Record record;
			record.type = static_cast<unsigned char>(bin[at++]);
			if ((record.type & 0x80) && at < bin.size())
				record.type = (record.type & 0x7F) | ((static_cast<unsigned char>(bin[at++]) & 0x7F) << 7);
			size_t size = 0;
			for (int i = 0, shift = 0; i < 4 && at < bin.size(); ++i, shift += 7)
			{
				const unsigned char c = static_cast<unsigned char>(bin[at++]);
				size |= static_cast<size_t>(c & 0x7F) << shift;
				if (!(c & 0x80))
					break;
			}
			record.data = bin.substr(at, size);
			records.push_back(record);
			at += size;
		}
		return records;
	}

	std::string Write(const Record& record)
	{
		std::string out;
		if (record.type < 0x80)
			out += static_cast<char>(record.type);
		else
		{
			out += static_cast<char>((record.type & 0x7F) | 0x80);
			out += static_cast<char>(record.type >> 7);
		}
		size_t size = record.data.size();
		do
		{
			const unsigned char c = size & 0x7F;
			size >>= 7;
			out += static_cast<char>(c | (size ? 0x80 : 0));
		} while (size);
		return out + record.data;
	}

	unsigned int Uint32(const std::string& data, size_t at)
	{
		unsigned int value = 0;
		for (int i = 3; i >= 0; --i)
			value = (value << 8) | static_cast<unsigned char>(data[at + i]);
		return value;
	}

	// Rewrites a sheet stream the way SheetJS writes it: in each row, a cell record (types 1 to 7) whose column is the
	// one after the previous cell becomes the short record (type + 11) without its 4-byte column. A whole number in a
	// BrtCellReal becomes a BrtShortRk (an RK integer: the value shifted left by 2, bit 1 set), which the xlsb writer
	// does not write itself.
	std::string Shorten(const std::string& bin, std::map<int, int>& shortTypes)
	{
		std::string out;
		long long previous = -2;
		for (Record record : Records(bin))
		{
			if (0 == record.type)
				previous = -2;
			else if (1 <= record.type && record.type <= 7 && record.data.size() >= 8)
			{
				const long long column = Uint32(record.data, 0);
				if (column == previous + 1)
				{
					record.type += 11;
					record.data.erase(0, 4);
					if (16 == record.type && record.data.size() == 12)
					{
						double value = 0;
						std::memcpy(&value, record.data.data() + 4, sizeof(value));
						if (value == std::floor(value) && std::fabs(value) < (1 << 29))
						{
							const unsigned int rk = (static_cast<unsigned int>(static_cast<int>(value)) << 2) | 0x2;
							record.type = 13;
							record.data.resize(4);
							for (int i = 0; i < 4; ++i)
								record.data += static_cast<char>((rk >> (8 * i)) & 0xFF);
						}
					}
					++shortTypes[record.type];
				}
				previous = column;
			}
			out += Write(record);
		}
		return out;
	}

	// kCells -> xlsb (x2t) -> the same xlsb with short cell records; checks that every short record type is in it.
	void MakeShortXlsb(std::wstring& xlsb)
	{
		std::wstring xlsx;
		ASSERT_TRUE(EditXlsxPart(kSimple, kSheet, "<sheetData>[\\s\\S]*?</sheetData>", kCells, xlsx));
		const std::wstring dir = GetWorkDir();
		const std::wstring longXlsb = dir + FILE_SEPARATOR_STR + L"long.xlsb";
		std::string error;
		ASSERT_TRUE(ConvertTo(xlsx, longXlsb, dir, error)) << error;
		std::map<int, int> shortTypes;
		std::wstring edited;
		ASSERT_TRUE(TransformXlsxPart(
			longXlsb, kSheetBin, [&](const std::string& bin) { return Shorten(bin, shortTypes); }, edited));
		for (int type = 12; type <= 18; ++type)
			EXPECT_LT(0, shortTypes[type]) << "no short record of type " << type << " in the test file";
		// B1, C1 (Rk), D1, E1, F1, G1, H1, I1, J1 (Rk) and D2
		EXPECT_EQ(10, shortTypes[12] + shortTypes[13] + shortTypes[14] + shortTypes[15] + shortTypes[16] +
						  shortTypes[17] + shortTypes[18]);
		xlsb = dir + FILE_SEPARATOR_STR + L"short.xlsb";
		std::filesystem::copy_file(std::filesystem::path(edited), std::filesystem::path(xlsb));
	}

	std::string Texts(const std::string& xml)
	{
		std::string text;
		const std::regex re("<t(?:\\s[^>]*)?>([^<]*)</t>");
		for (std::sregex_iterator it(xml.begin(), xml.end(), re), end; it != end; ++it)
			text += (*it)[1].str();
		return text;
	}

	// The type and the shown value of the cell `ref`: the text of a shared or inline string, otherwise its <v>.
	// Returns false if the cell is not in the sheet.
	bool Cell(const std::string& sheet, const std::string& sharedStrings, const std::string& ref, std::string& type,
			  std::string& value)
	{
		std::smatch m;
		if (!std::regex_search(sheet, m, std::regex("<c r=\"" + ref + "\"([^>]*?)(/>|>([\\s\\S]*?)</c>)")))
			return false;
		const std::string attrs = m[1].str();
		const std::string body = m[3].str();
		std::smatch t;
		type = std::regex_search(attrs, t, std::regex("\\st=\"([^\"]*)\"")) ? t[1].str() : std::string("n");
		value.clear();
		std::smatch part;
		if ("inlineStr" == type)
		{
			if (std::regex_search(body, part, std::regex("<is>([\\s\\S]*?)</is>")))
				value = Texts(part[1].str());
			type = "text";
			return true;
		}
		if (std::regex_search(body, part, std::regex("<v[^>]*>([^<]*)</v>")))
			value = part[1].str();
		if ("s" == type || "str" == type)
		{
			if ("s" == type && !value.empty())
			{
				const int index = std::stoi(value);
				value.clear();
				int i = 0;
				const std::regex si("<si>([\\s\\S]*?)</si>");
				for (std::sregex_iterator it(sharedStrings.begin(), sharedStrings.end(), si), end; it != end;
					 ++it, ++i)
				{
					if (i == index)
					{
						value = Texts((*it)[1].str());
						break;
					}
				}
			}
			type = "text";
		}
		return true;
	}

	void ReadXlsx(const std::wstring& xlsx, std::string& sheet, std::string& sharedStrings)
	{
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		std::string error;
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		sheet = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR
							  L"sheet1.xml");
		sharedStrings = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"sharedStrings.xml");
		ASSERT_FALSE(sheet.empty()) << "no sheet1.xml";
	}

	void ExpectCells(const std::string& sheet, const std::string& sharedStrings)
	{
		const struct
		{
			const char* ref;
			const char* type;
			const char* value;
		} expected[] = {
			{"A1", "text", "alpha"},
			{"B1", "text", "beta"},
			{"C1", "n", "7"},
			{"D1", "n", "2.5"},
			{"E1", "b", "1"},
			{"F1", "e", "#N/A"},
			{"G1", "text", "qwerty"},
			{"J1", "n", "9"},
			{"A2", "text", "gamma"},
			{"C2", "n", "3"},
			{"D2", "text", "delta"},
			{"B3", "n", "7.25"},
		};
		for (const auto& cell : expected)
		{
			std::string type, value;
			EXPECT_TRUE(Cell(sheet, sharedStrings, cell.ref, type, value)) << cell.ref << " is missing:\n" << sheet;
			EXPECT_EQ(cell.type, type) << cell.ref;
			EXPECT_EQ(cell.value, value) << cell.ref;
		}
		// The blank cells stay without a value, and nothing lands between the cells of row 2.
		for (const char* ref : {"H1", "I1", "B2"})
		{
			std::string type, value;
			if (Cell(sheet, sharedStrings, ref, type, value))
				EXPECT_EQ("", value) << ref;
		}
	}
}

TEST(XlsbShortCells, KeepsCellsInXlsx)
{
	std::wstring xlsb;
	ASSERT_NO_FATAL_FAILURE(MakeShortXlsb(xlsb));
	const std::wstring dir = GetWorkDir();
	const std::wstring xlsx = dir + FILE_SEPARATOR_STR + L"result.xlsx";
	std::string error;
	ASSERT_TRUE(ConvertTo(xlsb, xlsx, dir, error)) << error;
	std::string sheet, sharedStrings;
	ASSERT_NO_FATAL_FAILURE(ReadXlsx(xlsx, sheet, sharedStrings));
	ExpectCells(sheet, sharedStrings);
}

TEST(XlsbShortCells, KeepsCellsInEditor)
{
	std::wstring xlsb;
	ASSERT_NO_FATAL_FAILURE(MakeShortXlsb(xlsb));
	const std::wstring openDir = GetWorkDir();
	const std::wstring saveDir = GetWorkDir();
	const std::wstring bin = openDir + FILE_SEPARATOR_STR + L"Editor.bin";
	const std::wstring back = saveDir + FILE_SEPARATOR_STR + L"result.xlsx";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(xlsb, bin, openDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET)))
		<< "xlsb -> Editor.bin";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, back, saveDir, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET,
											  AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX)))
		<< "Editor.bin -> xlsx";
	std::string sheet, sharedStrings;
	ASSERT_NO_FATAL_FAILURE(ReadXlsx(back, sheet, sharedStrings));
	ExpectCells(sheet, sharedStrings);
}
