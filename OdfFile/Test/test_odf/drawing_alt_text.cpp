// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// The alternative text of drawings: svg:title and svg:desc in ODF, the title and descr attributes of cNvPr / docPr
// in OOXML. Both must survive ODS/ODP/ODT -> OOXML and XLSX/PPTX -> ODS/ODP for pictures and for shapes.
//
// Every fixture holds the picture Picture1 (title "Logo & name", description "Picture: größer < kleiner"), the
// shape Shape1 (title "Box title", description "Box description") and the shape NoAlt without alternative text
// (in the ODF fixtures it has an empty svg:title). The ODT fixture has only the two shapes. The XLSX and PPTX
// fixtures are the ODS and ODP fixtures converted to OOXML, with the attributes added.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	const std::wstring kPictureTitle = L"Logo &amp; name";
	const std::wstring kPictureDesc = L"Picture: größer &lt; kleiner";

	// The start tag of the element with the attribute name="<name>" (cNvPr, docPr), or "" if there is none.
	std::wstring start_tag_with_name(const std::wstring& xml, const std::wstring& tag, const std::wstring& name)
	{
		for (size_t pos = xml.find(L"<" + tag + L" "); pos != std::wstring::npos;
			 pos = xml.find(L"<" + tag + L" ", pos + 1))
		{
			const size_t end = xml.find(L'>', pos);
			if (end == std::wstring::npos)
				break;
			const std::wstring start_tag = xml.substr(pos, end - pos + 1);
			if (start_tag.find(L" name=\"" + name + L"\"") != std::wstring::npos)
				return start_tag;
		}
		return std::wstring();
	}

	// The text of the drawing element with draw:name="<name>" up to its end tag (no nesting of the same element
	// is expected in the fixtures), or "" if there is none.
	std::wstring odf_drawing(const std::wstring& xml, const std::wstring& name)
	{
		const size_t at = xml.find(L"draw:name=\"" + name + L"\"");
		if (at == std::wstring::npos)
			return std::wstring();
		const size_t start = xml.rfind(L'<', at);
		const size_t name_end = xml.find_first_of(L" >", start);
		const std::wstring element = xml.substr(start + 1, name_end - start - 1);
		const size_t end = xml.find(L"</" + element + L">", at);
		if (end == std::wstring::npos)
			return xml.substr(start, xml.find(L'>', at) - start + 1);
		return xml.substr(start, end + element.size() + 3 - start);
	}

	// The first child element of an element text, e.g. "<svg:title>" for "<draw:rect ...><svg:title>...".
	std::wstring first_child(const std::wstring& element)
	{
		const size_t start_end = element.find(L'>');
		const size_t child = element.find(L'<', start_end);
		if (child == std::wstring::npos)
			return std::wstring();
		return element.substr(child, element.find_first_of(L" >/", child + 1) - child + 1);
	}

	void expect_cnvpr_alt_text(const std::wstring& xml, const std::wstring& tag)
	{
		const std::wstring picture = start_tag_with_name(xml, tag, L"Picture1");
		ASSERT_FALSE(picture.empty()) << "no " << std::string(tag.begin(), tag.end()) << " for Picture1";
		EXPECT_NE(picture.find(L"descr=\"" + kPictureDesc + L"\""), std::wstring::npos);
		EXPECT_NE(picture.find(L"title=\"" + kPictureTitle + L"\""), std::wstring::npos);

		const std::wstring shape = start_tag_with_name(xml, tag, L"Shape1");
		ASSERT_FALSE(shape.empty()) << "no " << std::string(tag.begin(), tag.end()) << " for Shape1";
		EXPECT_NE(shape.find(L"descr=\"Box description\""), std::wstring::npos);
		EXPECT_NE(shape.find(L"title=\"Box title\""), std::wstring::npos);

		const std::wstring no_alt = start_tag_with_name(xml, tag, L"NoAlt");
		ASSERT_FALSE(no_alt.empty()) << "no " << std::string(tag.begin(), tag.end()) << " for NoAlt";
		EXPECT_EQ(no_alt.find(L"descr="), std::wstring::npos);
		EXPECT_EQ(no_alt.find(L"title="), std::wstring::npos);
	}

	void expect_odf_alt_text(const std::wstring& content)
	{
		const std::wstring alt_picture = L"<svg:title>" + kPictureTitle + L"</svg:title><svg:desc>" + kPictureDesc +
										 L"</svg:desc>";
		const std::wstring alt_shape = L"<svg:title>Box title</svg:title><svg:desc>Box description</svg:desc>";

		const std::wstring picture = odf_drawing(content, L"Picture1");
		ASSERT_FALSE(picture.empty()) << "no drawing Picture1";
		const size_t picture_alt = picture.find(alt_picture);
		EXPECT_NE(picture_alt, std::wstring::npos) << std::string(picture.begin(), picture.end());
		if (picture.compare(0, 11, L"<draw:frame") == 0)
		{
			// In a frame the alternative text follows the content (draw:image, draw:text-box)
			const size_t image = picture.find(L"<draw:image");
			const size_t text_box = picture.find(L"<draw:text-box");
			EXPECT_TRUE(image != std::wstring::npos || text_box != std::wstring::npos);
			if (image != std::wstring::npos)
				EXPECT_LT(image, picture_alt);
			if (text_box != std::wstring::npos)
				EXPECT_LT(text_box, picture_alt);
		}

		const std::wstring shape = odf_drawing(content, L"Shape1");
		ASSERT_FALSE(shape.empty()) << "no drawing Shape1";
		const size_t shape_alt = shape.find(alt_shape);
		EXPECT_NE(shape_alt, std::wstring::npos) << std::string(shape.begin(), shape.end());
		if (shape.compare(0, 11, L"<draw:frame") != 0)
			EXPECT_EQ(first_child(shape), L"<svg:title>"); // in a shape it comes first

		const std::wstring no_alt = odf_drawing(content, L"NoAlt");
		ASSERT_FALSE(no_alt.empty()) << "no drawing NoAlt";
		EXPECT_EQ(no_alt.find(L"<svg:title"), std::wstring::npos);
		EXPECT_EQ(no_alt.find(L"<svg:desc"), std::wstring::npos);
	}

	// drawing_alt_text_group.{pptx,docx}: the group Group1 has the title "Group title" and the description
	// "Group description"; its first shape NoAlt has no alternative text. The group keeps it, NoAlt gets none.
	void expect_group_alt_text(const std::wstring& content)
	{
		const std::wstring group = odf_drawing(content, L"Group1");
		ASSERT_EQ(group.compare(0, 8, L"<draw:g "), 0) << std::string(group.begin(), group.end());
		// svg:title and svg:desc are the first children of draw:g
		const std::wstring alt_group = L"<svg:title>Group title</svg:title><svg:desc>Group description</svg:desc>";
		EXPECT_EQ(group.compare(group.find(L'>') + 1, alt_group.size(), alt_group), 0)
			<< std::string(group.begin(), group.end());

		const std::wstring no_alt = odf_drawing(content, L"NoAlt");
		ASSERT_FALSE(no_alt.empty()) << "no drawing NoAlt";
		EXPECT_EQ(no_alt.find(L"<svg:title"), std::wstring::npos) << std::string(no_alt.begin(), no_alt.end());
		EXPECT_EQ(no_alt.find(L"<svg:desc"), std::wstring::npos) << std::string(no_alt.begin(), no_alt.end());
	}
}

TEST(OdsToXlsx, DrawingAltTextIsKept)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/drawing_alt_text.ods");
	ASSERT_FALSE(dir.empty()) << "ODS -> XLSX conversion failed";
	const std::wstring drawing = read_part(dir, L"xl/drawings/drawing1.xml");
	ASSERT_FALSE(drawing.empty()) << "xl/drawings/drawing1.xml is missing";
	expect_cnvpr_alt_text(drawing, L"xdr:cNvPr");
}

TEST(OdpToPptx, DrawingAltTextIsKept)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/drawing_alt_text.odp");
	ASSERT_FALSE(dir.empty()) << "ODP -> PPTX conversion failed";
	const std::wstring slide = read_part(dir, L"ppt/slides/slide1.xml");
	ASSERT_FALSE(slide.empty()) << "ppt/slides/slide1.xml is missing";
	expect_cnvpr_alt_text(slide, L"p:cNvPr");
}

TEST(OdtToDocx, ShapeAltTextIsKept)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/drawing_alt_text.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	ASSERT_FALSE(document.empty()) << "word/document.xml is missing";

	const std::wstring shape = start_tag_with_name(document, L"wp:docPr", L"Shape1");
	ASSERT_FALSE(shape.empty()) << "no wp:docPr for Shape1";
	EXPECT_NE(shape.find(L"descr=\"Box description\""), std::wstring::npos);
	EXPECT_NE(shape.find(L"title=\"Box title\""), std::wstring::npos);

	const std::wstring no_alt = start_tag_with_name(document, L"wp:docPr", L"NoAlt");
	ASSERT_FALSE(no_alt.empty()) << "no wp:docPr for NoAlt";
	EXPECT_EQ(no_alt.find(L"descr="), std::wstring::npos);
	EXPECT_EQ(no_alt.find(L"title="), std::wstring::npos);
}

TEST(XlsxToOds, DrawingAltTextIsKept)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/drawing_alt_text.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	expect_odf_alt_text(content);
}

TEST(PptxToOdp, DrawingAltTextIsKept)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/drawing_alt_text.pptx");
	ASSERT_FALSE(dir.empty()) << "PPTX -> ODP conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	expect_odf_alt_text(content);
}

TEST(PptxToOdp, GroupAltTextStaysOnTheGroup)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/drawing_alt_text_group.pptx");
	ASSERT_FALSE(dir.empty()) << "PPTX -> ODP conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	expect_group_alt_text(content);
}

TEST(DocxToOdt, GroupAltTextStaysOnTheGroup)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/drawing_alt_text_group.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	expect_group_alt_text(content);
}
