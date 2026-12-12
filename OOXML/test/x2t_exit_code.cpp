/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// x2t's exit code. The process exit status keeps only the low byte of main()'s return value, and the
// document server's FileConverter takes exit 0 as a successful conversion. An error code that is
// not one of the AVS_FILEUTILS_ERROR_* used to come out as exit 0 (AVS_ERROR_UNEXPECTED, which the
// ODF reader returns for any exception, e.g. running out of memory) or 4 (AVS_ERROR_FILEFORMAT).

#include "common.h"

#include "../../Common/OfficeFileErrorDescription.h"
#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"
#include "../../X2tConverter/src/cextracttools.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
	// What the process exit status of x2t would be (POSIX keeps the low byte)
	int ExitStatus(_UINT32 result)
	{
		return NExtractTools::getReturnErrorCode(result) & 0xFF;
	}
}

TEST(X2tExitCode, SuccessIsZero)
{
	EXPECT_EQ(0, NExtractTools::getReturnErrorCode(0));
}

TEST(X2tExitCode, FileUtilsErrorsKeepTheirCode)
{
	// The codes FileConverter knows (server/Common/sources/constants.js: CONVERT = -80, ...)
	EXPECT_EQ(1, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_UNKNOWN));
	EXPECT_EQ(80, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT));
	EXPECT_EQ(83, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_TIMEOUT));
	EXPECT_EQ(86, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_CORRUPTED));
	EXPECT_EQ(88, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_PARAMS));
	EXPECT_EQ(89, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_NEED_PARAMS));
	EXPECT_EQ(90, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_DRM));
	EXPECT_EQ(91, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_PASSWORD));
	EXPECT_EQ(93, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_LIMITS));
	EXPECT_EQ(94, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_ROWLIMITS));
	EXPECT_EQ(95, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_DETECT));
	EXPECT_EQ(96, NExtractTools::getReturnErrorCode(AVS_FILEUTILS_ERROR_CONVERT_CELLLIMITS));
}

TEST(X2tExitCode, OtherErrorsAreConversionErrors)
{
	for (_UINT32 result : {(_UINT32)AVS_ERROR_UNEXPECTED, (_UINT32)AVS_ERROR_MEMORY, (_UINT32)AVS_ERROR_FILEFORMAT,
						   (_UINT32)AVS_ERROR_PASSWORD, (_UINT32)AVS_ERROR_DRM, (_UINT32)AVS_ODTFILE_ERROR_CONVERT,
						   (_UINT32)AVS_OFFICEPDFREADER_ERROR_NOT_ENOUGH_MEMORY, (_UINT32)AVS_FILEUTILS_ERROR_FIRST,
						   (_UINT32)(AVS_ERROR_FIRST + AVS_FILEUTILS_ERROR_FIRST),
						   (_UINT32)(AVS_ERROR_FIRST + AVS_FILEUTILS_ERROR_FIRST + 0x100), 1u, 0xFFFFFFFFu})
	{
		EXPECT_EQ(80, NExtractTools::getReturnErrorCode(result)) << std::hex << result;
	}
}

TEST(X2tExitCode, NoFailureExitsWithZero)
{
	EXPECT_EQ(0, ExitStatus(0));
	for (_UINT32 offset = 0; offset < 0x2000; ++offset)
	{
		_UINT32 result = (_UINT32)AVS_ERROR_FIRST + offset;
		EXPECT_NE(0, ExitStatus(result)) << std::hex << result;
	}
}

// An ODF package without mimetype and manifest, given as ODS: the ODF reader can't tell what kind of
// document it is and converted nothing, but reported success, so x2t wrote an empty workbook and
// exited with 0.
TEST(X2tExitCode, UnrecognisedOdfPackageFailsTheConversion)
{
	std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"ods2bin" FILE_SEPARATOR_STR L"untyped.ods";
	ASSERT_TRUE(NSFile::CFileBinary::Exists(source));

	std::wstring workDir = GetWorkDir();
	std::wstring tempDir = workDir + FILE_SEPARATOR_STR + L"temp";
	std::wstring bin = workDir + FILE_SEPARATOR_STR + L"Editor.bin";
	NSDirectory::CreateDirectory(tempDir);

	int code = ConvertFile(CreateParamsFile(source, bin, tempDir, AVS_OFFICESTUDIO_FILE_SPREADSHEET_ODS,
											AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET));
	EXPECT_EQ(80, code);
	EXPECT_FALSE(NSFile::CFileBinary::Exists(bin));
}

// The crash test's ODS with <text:s text:c="2147483647"/> in a cell: opening it (ODS -> Editor.bin, the
// params the document server sends) exited with 0 and wrote nothing. The space count is limited now, so
// the file opens.
TEST(X2tExitCode, HugeTextSpaceCountOpens)
{
	std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"ods2bin" FILE_SEPARATOR_STR L"text_s_count_2147483647.ods";
	ASSERT_TRUE(NSFile::CFileBinary::Exists(source));

	std::wstring workDir = GetWorkDir();
	std::wstring tempDir = workDir + FILE_SEPARATOR_STR + L"temp";
	std::wstring bin = workDir + FILE_SEPARATOR_STR + L"Editor.bin";
	NSDirectory::CreateDirectory(tempDir);

	EXPECT_EQ(0, ConvertFile(CreateParamsFile(source, bin, tempDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET)));
	EXPECT_TRUE(NSFile::CFileBinary::Exists(bin));
}
