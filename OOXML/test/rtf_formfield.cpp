/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// RTF form fields (\formfield inside a field instruction) through rtf -> docx.
//
// RtfFieldInstReader::ExecuteCommand ran off the end of the bool function in
// its "formfield" and "ffdeftext" branches. Both destinations follow \*, so the
// reader skips the group again when ExecuteCommand returns false: with a
// garbage return value the group that was already read was skipped a second
// time, the reader state stack was popped once too often, and x2t aborted with
// std::length_error on every RTF with a form field.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
	std::wstring WriteRtf(const std::wstring& dir, const std::string& rtf)
	{
		std::wstring path = dir + FILE_SEPARATOR_STR + L"in.rtf";
		NSFile::CFileBinary oFile;
		oFile.CreateFile(path);
		oFile.WriteFile(rtf.data(), (DWORD)rtf.size());
		oFile.CloseFile();
		return path;
	}

	// word/document.xml of the DOCX x2t writes for `rtf`, or "" (and a
	// test failure) if the conversion or the unpacking fails.
	std::string ConvertToDocumentXml(const std::string& rtf)
	{
		std::wstring workDir = GetWorkDir();
		std::wstring docx = workDir + FILE_SEPARATOR_STR + L"out.docx";
		std::string error;
		if (!ConvertTo(WriteRtf(workDir, rtf), docx, workDir, error))
		{
			ADD_FAILURE() << error;
			return std::string();
		}
		std::wstring unpacked = workDir + FILE_SEPARATOR_STR + L"out";
		if (!Unpack(docx, unpacked, error))
		{
			ADD_FAILURE() << error;
			return std::string();
		}
		std::string xml;
		std::wstring documentXml = unpacked + FILE_SEPARATOR_STR + L"word" + FILE_SEPARATOR_STR + L"document.xml";
		if (!NSFile::CFileBinary::ReadAllTextUtf8A(documentXml, xml))
			ADD_FAILURE() << "cannot read " << U_TO_UTF8(documentXml);
		return xml;
	}
}

class RtfFormField : public ::testing::Test
{
protected:
	void TearDown() override { RemoveWorkDirs(); }
};

// A text form field: the field converts with its form field data, and its
// result and the paragraph after it survive.
TEST_F(RtfFormField, TextFieldKeepsResultAndFollowingText)
{
	std::string xml = ConvertToDocumentXml(
		"{\\rtf1\\ansi{\\field{\\*\\fldinst {FORMTEXT {\\*\\formfield{\\ffname A}}}}{\\fldrslt result}}\\par after\\par}");

	EXPECT_NE(std::string::npos, xml.find("<w:ffData>")) << xml;
	EXPECT_NE(std::string::npos, xml.find("<w:name w:val=\"A\"/>")) << xml;
	EXPECT_NE(std::string::npos, xml.find("FORMTEXT")) << xml;
	EXPECT_NE(std::string::npos, xml.find(">result</w:t>")) << xml;
	EXPECT_NE(std::string::npos, xml.find(">after</w:t>")) << xml;
}

// A check box form field, as Word writes it (\ffname as a \* destination).
TEST_F(RtfFormField, CheckBox)
{
	std::string xml = ConvertToDocumentXml(
		"{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Arial;}}\\pard {\\field{\\*\\fldinst { FORMCHECKBOX }"
		"{{\\*\\formfield{\\fftype1\\ffres25\\ffhps20\\ffdefres0{\\*\\ffname Check1}}}}}{\\fldrslt }}after\\par}");

	EXPECT_NE(std::string::npos, xml.find("<w:checkBox>")) << xml;
	EXPECT_NE(std::string::npos, xml.find("<w:name w:val=\"Check1\"/>")) << xml;
	EXPECT_NE(std::string::npos, xml.find(">after</w:t>")) << xml;
}

// \ffdeftext directly in the field instruction is skipped, and only once.
TEST_F(RtfFormField, DefaultTextInFieldInstructionIsSkippedOnce)
{
	std::string xml = ConvertToDocumentXml(
		"{\\rtf1\\ansi{\\field{\\*\\fldinst {FORMTEXT {\\*\\ffdeftext dflt}}}{\\fldrslt result}}\\par after\\par}");

	EXPECT_EQ(std::string::npos, xml.find("dflt")) << xml;
	EXPECT_NE(std::string::npos, xml.find(">result</w:t>")) << xml;
	EXPECT_NE(std::string::npos, xml.find(">after</w:t>")) << xml;
}

// \fftypetxtN is the type of a text form field (1 = number).
TEST_F(RtfFormField, TextFieldType)
{
	std::string xml = ConvertToDocumentXml(
		"{\\rtf1\\ansi{\\field{\\*\\fldinst {FORMTEXT {\\*\\formfield{\\fftype0\\fftypetxt1{\\*\\ffname N}}}}}"
		"{\\fldrslt 42}}\\par}");

	EXPECT_NE(std::string::npos, xml.find("<w:textInput><w:type w:val=\"number\"/>")) << xml;
}
