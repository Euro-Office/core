// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF -> OOXML of a chart object (draw:object xlink:href="./Object 1"): the chart document is
// read for the conversion of the object and released after it. Before, every draw:object kept its
// document until the whole conversion ended, so a sheet with a dozen charts whose local tables
// hold 35k rows each kept all of them (~1.9 GB) alive at once.

#include "gtest/gtest.h"

#include "common.h"

#include "DesktopEditor/common/Directory.h"
#include "Reader/Converter/docx_conversion_context.h"
#include "Reader/Converter/docx_package.h"
#include "Reader/Converter/pptx_package.h"
#include "Reader/Converter/xlsx_package.h"
#include "Reader/Converter/xlsxconversioncontext.h"
#include "Reader/Format/draw_frame.h"
#include "Reader/Format/draw_page.h"
#include "Reader/Format/odf_document_impl.h"
#include "Reader/Format/office_body.h"
#include "Reader/Format/office_document.h"
#include "Reader/Format/office_presentation.h"
#include "Reader/Format/office_spreadsheet.h"
#include "Reader/Format/office_text.h"
#include "Reader/Format/table.h"
#include "Reader/Format/text_elements.h"

#include <string>
#include <vector>

namespace
{
using namespace cpdoccore;
using namespace cpdoccore::odf_reader;

void find_objects(office_element* element, std::vector<draw_object*>& objects);

void find_objects(const office_element_ptr_array& elements, std::vector<draw_object*>& objects)
{
    for (size_t i = 0; i < elements.size(); ++i)
        find_objects(elements[i].get(), objects);
}

// The draw:object elements in the containers the fixtures use.
void find_objects(office_element* element, std::vector<draw_object*>& objects)
{
    if (!element)
        return;
    if (draw_object* object = dynamic_cast<draw_object*>(element))
        objects.push_back(object);
    else if (office_document_content* content = dynamic_cast<office_document_content*>(element))
        find_objects(content->office_body_.get(), objects);
    else if (office_body* body = dynamic_cast<office_body*>(element))
        find_objects(body->content(), objects);
    else if (office_spreadsheet* sheets = dynamic_cast<office_spreadsheet*>(element))
        find_objects(sheets->content_, objects);
    else if (table_table* table = dynamic_cast<table_table*>(element))
        find_objects(table->table_shapes_.get(), objects);
    else if (table_shapes* shapes = dynamic_cast<table_shapes*>(element))
        find_objects(shapes->get_content(), objects);
    else if (office_text* text = dynamic_cast<office_text*>(element))
        find_objects(text->get_content(), objects);
    else if (text::p* paragraph = dynamic_cast<text::p*>(element))
        find_objects(paragraph->paragraph_.content_, objects);
    else if (office_presentation* presentation = dynamic_cast<office_presentation*>(element))
        find_objects(presentation->pages_, objects);
    else if (draw_page* page = dynamic_cast<draw_page*>(element))
        find_objects(page->content_, objects);
    else if (draw_frame* frame = dynamic_cast<draw_frame*>(element))
        find_objects(frame->content_, objects);
}

class ObjectDocumentReleased : public ::testing::Test
{
protected:
    void TearDown() override
    {
        if (!temp_.empty())
            NSDirectory::DeleteDirectory(temp_);
    }

    boost::shared_ptr<odf_document> read(const std::wstring& fixture)
    {
        temp_ = NSDirectory::CreateDirectoryWithUniqueName(L"ExampleFiles");
        const std::wstring unpacked = temp_ + FILE_SEPARATOR_STR + L"odf";
        NSDirectory::CreateDirectory(unpacked);
        return ReadOdfDocument(fixture, temp_, unpacked);
    }

    std::wstring output_dir()
    {
        const std::wstring dir = temp_ + FILE_SEPARATOR_STR + L"ooxml";
        NSDirectory::CreateDirectory(dir);
        return dir;
    }

    // The chart object of the document, after the conversion.
    static draw_object* chart_object(odf_document& document)
    {
        std::vector<draw_object*> objects;
        find_objects(document.get_impl()->get_content(), objects);
        return objects.size() == 1 ? objects[0] : NULL;
    }

    std::wstring temp_;
};
} // namespace

TEST_F(ObjectDocumentReleased, OdsChart)
{
    boost::shared_ptr<odf_document> document = read(L"ExampleFiles/chart_bar_two_series.ods");
    ASSERT_TRUE(document);

    oox::package::xlsx_document output;
    oox::xlsx_conversion_context context(document.get());
    context.set_output_document(&output);
    context.set_font_directory(L"");
    ASSERT_TRUE(document->xlsx_convert(context));

    const std::wstring dir = output_dir();
    output.write(dir);
    EXPECT_NE(read_part(dir, L"xl/charts/chart1.xml").find(L"<c:barChart>"), std::wstring::npos);

    draw_object* object = chart_object(*document);
    ASSERT_TRUE(object);
    EXPECT_FALSE(object->odf_document_);
}

TEST_F(ObjectDocumentReleased, OdtChart)
{
    boost::shared_ptr<odf_document> document = read(L"ExampleFiles/chart_series_name_ampersand.odt");
    ASSERT_TRUE(document);

    oox::package::docx_document output;
    oox::docx_conversion_context context(document.get());
    context.set_output_document(&output);
    context.set_font_directory(L"");
    ASSERT_TRUE(document->docx_convert(context));

    const std::wstring dir = output_dir();
    output.write(dir);
    EXPECT_NE(read_part(dir, L"word/charts/chart1.xml").find(L"<c:barChart>"), std::wstring::npos);

    draw_object* object = chart_object(*document);
    ASSERT_TRUE(object);
    EXPECT_FALSE(object->odf_document_);
}

TEST_F(ObjectDocumentReleased, OdpChart)
{
    boost::shared_ptr<odf_document> document = read(L"ExampleFiles/chart_bar_two_series.odp");
    ASSERT_TRUE(document);

    oox::package::pptx_document output;
    boost::shared_ptr<oox::pptx_conversion_context> context = Convert(document, &output);

    const std::wstring dir = output_dir();
    output.write(dir);
    EXPECT_NE(read_part(dir, L"ppt/charts/chart1.xml").find(L"<c:barChart>"), std::wstring::npos);

    draw_object* object = chart_object(*document);
    ASSERT_TRUE(object);
    EXPECT_FALSE(object->odf_document_);
}
