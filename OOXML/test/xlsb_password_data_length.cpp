/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsb -> xlsx: the password data of BrtBookProtectionIso and BrtFileSharingIso (hash and salt, each a 4-byte
// length and the bytes). A length that runs past the end of the record used to be read anyway, one byte per step,
// with the missing bytes made up: up to 2 GB for one record. Such data cannot be read and is now left out; the
// fields before it are kept.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
	const std::wstring kFmla =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsb2xlsx" FILE_SEPARATOR_STR L"fmla.xlsb";

	const unsigned kBrtFileSharingIso = 676;
	const unsigned kBrtBookProtectionIso = 677;

	// Bytes 0..63 and 100..115.
	const std::string kBookHash =
		"AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4vMDEyMzQ1Njc4OTo7PD0+Pw==";
	const std::string kBookSalt = "ZGVmZ2hpamtsbW5vcHFycw==";
	// Bytes 128..191.
	const std::string kSharingHash =
		"gIGCg4SFhoeIiYqLjI2Oj5CRkpOUlZaXmJmam5ydnp+goaKjpKWmp6ipqqusra6vsLGys7S1tre4ubq7vL2+vw==";

	std::string UInt(uint32_t value, size_t bytes)
	{
		std::string data;
		for (size_t i = 0; i < bytes; ++i)
			data += static_cast<char>((value >> (8 * i)) & 0xFF);
		return data;
	}

	std::string Bytes(unsigned first, unsigned count)
	{
		std::string bytes;
		for (unsigned i = 0; i < count; ++i)
			bytes += static_cast<char>(first + i);
		return bytes;
	}

	// XLWideString: 4-byte character count, then UTF-16LE; ASCII only here.
	std::string WideString(const std::string& text)
	{
		std::string data = UInt(static_cast<uint32_t>(text.size()), 4);
		for (char c : text)
			data += std::string(1, c) + '\0';
		return data;
	}

	// Record type (2 bytes here) and size, 7 bits per byte; the high bit says that another byte follows.
	std::string Record(unsigned type, const std::string& payload)
	{
		std::string data;
		data += static_cast<char>((type & 0x7F) | 0x80);
		data += static_cast<char>(type >> 7);
		size_t size = payload.size();
		do
		{
			unsigned char byte = size & 0x7F;
			size >>= 7;
			data += static_cast<char>(size ? (byte | 0x80) : byte);
		} while (size);
		return data + payload;
	}

	// BrtBookProtectionIso with lockStructure, the workbook password data (hash 0..63, salt 100..115, SHA-512)
	// behind `bookHashLength`, and the revision password data given as raw bytes.
	std::string BookProtection(uint32_t bookHashLength, const std::string& revisions)
	{
		return UInt(100000, 4) + UInt(100000, 4) + UInt(1, 2) +
			   UInt(bookHashLength, 4) + Bytes(0, 64) + UInt(16, 4) + Bytes(100, 16) + WideString("SHA-512") +
			   revisions;
	}

	// BrtFileSharingIso for user "Author" with hash 128..191 and the salt given as raw bytes (length included);
	// the algorithm name would follow the salt.
	std::string FileSharing(const std::string& salt)
	{
		return UInt(100000, 4) + UInt(0, 2) + WideString("Author") + UInt(64, 4) + Bytes(128, 64) + salt;
	}

	std::string NoRevisionPassword()
	{
		return UInt(0, 4) + UInt(0, 4) + UInt(0xFFFFFFFF, 4);
	}

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	// The start tag of the first `element` in `xml`, or "".
	std::string StartTag(const std::string& xml, const std::string& element)
	{
		const size_t begin = xml.find("<" + element + " ");
		if (begin == std::string::npos)
			return "";
		const size_t end = xml.find('>', begin);
		return end == std::string::npos ? "" : xml.substr(begin, end + 1 - begin);
	}

	// Puts the record behind BrtBeginBook (the first record of the fixture's workbook.bin), converts the file to
	// xlsx and returns the start tag of `element` in xl/workbook.xml.
	bool ConvertWithRecord(unsigned type, const std::string& payload, const std::string& element, std::string& tag)
	{
		const std::string record = Record(type, payload);
		std::wstring edited;
		if (!TransformXlsxPart(kFmla, L"xl/workbook.bin",
							   [&record](const std::string& bin)
							   {
								   // BrtBeginBook: type 131, no payload.
								   if (bin.size() < 3 || bin.compare(0, 3, "\x83\x01\x00", 3) != 0)
									   return bin;
								   return bin.substr(0, 3) + record + bin.substr(3);
							   },
							   edited))
			return false;

		const std::wstring work = GetWorkDir();
		const std::wstring xlsb = work + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring xlsx = work + FILE_SEPARATOR_STR + L"result.xlsx";
		std::filesystem::copy_file(std::filesystem::path(edited), std::filesystem::path(xlsb));
		std::string error;
		if (!ConvertTo(xlsb, xlsx, work, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::wstring unpacked = work + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(xlsx, unpacked, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		tag = StartTag(ReadAll(unpacked + FILE_SEPARATOR_STR + L"xl" FILE_SEPARATOR_STR L"workbook.xml"), element);
		if (tag.empty())
			ADD_FAILURE() << "no <" << element << "> in xl/workbook.xml";
		return !tag.empty();
	}
}

TEST(XlsbPasswordDataLength, ReadsPasswordDataThatFitsTheRecord)
{
	std::string protection;
	ASSERT_TRUE(ConvertWithRecord(kBrtBookProtectionIso, BookProtection(64, NoRevisionPassword()),
								  "workbookProtection", protection));

	EXPECT_EQ("SHA-512", XmlAttribute(protection, "workbookAlgorithmName"));
	EXPECT_EQ(kBookHash, XmlAttribute(protection, "workbookHashValue"));
	EXPECT_EQ(kBookSalt, XmlAttribute(protection, "workbookSaltValue"));
	EXPECT_EQ("100000", XmlAttribute(protection, "workbookSpinCount"));
	EXPECT_EQ("1", XmlAttribute(protection, "lockStructure"));
}

// The salt is the last length in the record: 64 KB announced, 8 bytes present.
TEST(XlsbPasswordDataLength, LengthPastTheRecordEndReadsNoBytes)
{
	std::string sharing;
	ASSERT_TRUE(ConvertWithRecord(kBrtFileSharingIso, FileSharing(UInt(0x10000, 4) + Bytes(160, 8)), "fileSharing",
								  sharing));

	const std::string salt = XmlAttribute(sharing, "saltValue");
	EXPECT_TRUE(salt.empty()) << "saltValue has " << salt.size() << " characters";

	// The fields before it are read as before.
	EXPECT_EQ(kSharingHash, XmlAttribute(sharing, "hashValue"));
	EXPECT_EQ("Author", XmlAttribute(sharing, "userName"));
	EXPECT_EQ("100000", XmlAttribute(sharing, "spinCount"));
}

// The largest length in the first byte buffer: nothing after it can be read either.
TEST(XlsbPasswordDataLength, LargestLengthReadsNoPasswordData)
{
	std::string protection;
	ASSERT_TRUE(ConvertWithRecord(kBrtBookProtectionIso, BookProtection(0xFFFFFFFF, NoRevisionPassword()),
								  "workbookProtection", protection));

	const std::string hash = XmlAttribute(protection, "workbookHashValue");
	EXPECT_TRUE(hash.empty()) << "workbookHashValue has " << hash.size() << " characters";
	EXPECT_TRUE(XmlAttribute(protection, "workbookSaltValue").empty());
	EXPECT_TRUE(XmlAttribute(protection, "workbookAlgorithmName").empty());

	// The fields before the password data are kept.
	EXPECT_EQ("100000", XmlAttribute(protection, "workbookSpinCount"));
	EXPECT_EQ("1", XmlAttribute(protection, "lockStructure"));
}
