// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// The name of an effect container is free text. Writing it back must escape it,
// so the part stays well-formed. The test is in this target because it links the
// format libraries that PPTX::Logic needs.

#include "gtest/gtest.h"

#include "../../../DesktopEditor/xml/include/xmlutils.h"
#include "../../../OOXML/Binary/Presentation/XmlWriter.h"
#include "../../../OOXML/PPTXFormat/Logic/EffectDag.h"

TEST(EffectContainer, NameIsEscaped)
{
    const std::wstring sName = L" name=\"a&quot;b&lt;c&gt;d&amp;e\"";

    XmlUtils::CXmlLiteReader oReader;
    ASSERT_TRUE(oReader.FromString(L"<effectDag" + sName + L"/>") && oReader.ReadNextNode());
    PPTX::Logic::EffectDag oContainer;
    oContainer.fromXML(oReader);
    ASSERT_TRUE(oContainer.name.IsInit());
    EXPECT_EQ(L"a\"b<c>d&e", *oContainer.name);

    NSBinPptxRW::CXmlWriter oWriter;
    oContainer.toXmlWriter(&oWriter);
    const std::wstring sWritten = oWriter.GetXmlString();
    EXPECT_NE(std::wstring::npos, sWritten.find(sName)) << sWritten;

    const std::wstring sXml = oContainer.toXML();
    EXPECT_NE(std::wstring::npos, sXml.find(sName)) << sXml;
}
