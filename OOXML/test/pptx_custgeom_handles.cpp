/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The adjust handles of a custom geometry (a:custGeom/a:ahLst) can mix a:ahXY and a:ahPolar, as in the
// presets mathNotEqual, blockArc or circularArrow written out as custom geometry. Slides are read with the
// CXmlNode based reader, which loaded the a:ahPolar handles first and then the a:ahXY handles into the same
// list by index from 0: the a:ahXY handles overwrote the a:ahPolar ones and the list ended with empty
// entries. An empty entry is written to Editor.bin as a record without content, which the reader cannot
// skip, so a presentation with such a shape could not be saved again (x2t stopped with std::terminate).
//
// The fixture is opened (PPTX -> Editor.bin) and saved (Editor.bin -> PPTX) in a child process, so the
// old abort fails the test instead of the whole suite. Fixture: ExampleFiles/pptx2bin/make_fixture.py.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace
{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
	const std::wstring kFixture =
		L"ExampleFiles" FILE_SEPARATOR_STR L"pptx2bin" FILE_SEPARATOR_STR L"mixed_handles.pptx";

	// Runs in the death-test child: opens the fixture as the editor does and saves it as PPTX.
	// Returns the child's exit code.
	int OpenAndSave(const std::wstring& bin, const std::wstring& binTemp, const std::wstring& pptx,
					const std::wstring& pptxTemp)
	{
		std::string error;
		if (!ConvertTo(kFixture, bin, binTemp, error))
			return 2;
		if (!ConvertTo(bin, pptx, pptxTemp, error))
			return 3;
		return 0;
	}

	// Opens and saves the fixture; `pptx` is the saved file.
	void SaveAgain(std::wstring& pptx)
	{
		ASSERT_TRUE(NSFile::CFileBinary::Exists(kFixture)) << "missing fixture";
		const std::wstring bin = GetWorkDir() + FILE_SEPARATOR_STR L"Editor.bin";
		const std::wstring binTemp = GetWorkDir();
		pptx = GetWorkDir() + FILE_SEPARATOR_STR L"result.pptx";
		const std::wstring pptxTemp = GetWorkDir();
		ASSERT_EXIT(
			{
				alarm(60);
				_exit(OpenAndSave(bin, binTemp, pptx, pptxTemp));
			},
			::testing::ExitedWithCode(0), "");
		ASSERT_TRUE(NSFile::CFileBinary::Exists(pptx)) << "no saved PPTX";
	}

	// The handles of the first a:ahLst in the slide, each as "xy <gdRefY> <x> <y>" or "polar <gdRefAng> <x> <y>"
	std::vector<std::string> Handles(const std::string& slide)
	{
		std::vector<std::string> handles;
		const size_t begin = slide.find("<a:ahLst>");
		const size_t end = slide.find("</a:ahLst>", begin);
		if (begin == std::string::npos || end == std::string::npos)
			return handles;
		for (size_t at = slide.find("<a:ah", begin + 1); at < end; at = slide.find("<a:ah", at + 1))
		{
			const bool xy = slide.compare(at, 7, "<a:ahXY") == 0;
			const bool polar = slide.compare(at, 10, "<a:ahPolar") == 0;
			if (!xy && !polar)
				continue;
			const std::string tag = slide.substr(at, slide.find('>', at) - at);
			const size_t pos = slide.find("<a:pos", at);
			handles.push_back(std::string(xy ? "xy " : "polar ") + XmlAttribute(tag, xy ? "gdRefY" : "gdRefAng") + " " +
							  XmlAttribute(slide, "x", pos) + " " + XmlAttribute(slide, "y", pos));
		}
		return handles;
	}
#endif
}

TEST(PptxCustGeomHandles, MixedHandlesSurviveSaving)
{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
	std::wstring pptx;
	SaveAgain(pptx);
#else
	GTEST_SKIP() << "needs death tests";
#endif
}

TEST(PptxCustGeomHandles, MixedHandlesKeepTheirOrder)
{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
	std::wstring pptx;
	ASSERT_NO_FATAL_FAILURE(SaveAgain(pptx));

	std::string error;
	const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR L"result";
	ASSERT_TRUE(Unpack(pptx, dir, error)) << error;
	const std::string slide = ReadFileBytes(dir + FILE_SEPARATOR_STR L"ppt" FILE_SEPARATOR_STR L"slides" FILE_SEPARATOR_STR
											L"slide1.xml");
	ASSERT_NE(std::string::npos, slide.find("<a:custGeom>")) << slide;

	const std::vector<std::string> expected = {"xy adj1 l t", "polar adj2 hc t", "xy adj3 r b"};
	EXPECT_EQ(expected, Handles(slide)) << slide;
#else
	GTEST_SKIP() << "needs death tests";
#endif
}
