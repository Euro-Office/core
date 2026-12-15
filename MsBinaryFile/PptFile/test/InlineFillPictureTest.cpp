// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Regression tests for a fill picture stored inside a shape's property table
// (OfficeArtFOPT, complex fillBlip) instead of in the picture store, as some
// OpenOffice-family writers do (for example a file saved by Apache OpenOffice).
// Reading such a property stopped at a null pointer; it must be stepped over so
// that the complex properties after it are still read from the right place.

#include "gtest/gtest.h"

#include "../Records/Drawing/ShapeProperties.h"
#include "../../../DesktopEditor/common/Directory.h"

#include <vector>

using namespace PPT;

namespace
{
    const unsigned short RT_OFFICE_ART_FOPT = 0xF00B;
    const unsigned short RT_OFFICE_ART_BLIP_JPEG = 0xF01D;
    const unsigned short BLIP_JPEG_INSTANCE = 0x46A;

    const unsigned short PID_FILL_BLIP = 390;
    const unsigned short PID_PIB_NAME = 261;
    const unsigned short FLAG_BLIP_ID = 0x4000;
    const unsigned short FLAG_COMPLEX = 0x8000;

    void AppendUInt16(std::vector<BYTE>& arData, unsigned short nValue)
    {
        arData.push_back((BYTE)(nValue & 0xFF));
        arData.push_back((BYTE)(nValue >> 8));
    }

    void AppendUInt32(std::vector<BYTE>& arData, _UINT32 nValue)
    {
        for (int i = 0; i < 4; ++i)
            arData.push_back((BYTE)(nValue >> (8 * i)));
    }

    void AppendHeader(std::vector<BYTE>& arData, unsigned short nVersion, unsigned short nInstance,
                      unsigned short nType, _UINT32 nLen)
    {
        AppendUInt16(arData, (unsigned short)((nInstance << 4) | nVersion));
        AppendUInt16(arData, nType);
        AppendUInt32(arData, nLen);
    }

    // A JPEG blip record: 16 byte UID, tag, then the picture bytes.
    std::vector<BYTE> MakeJpegBlip()
    {
        std::vector<BYTE> arBody(16, 0x11);
        arBody.push_back(0xFF);
        const BYTE arJpeg[] = {0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0x00, 0xFF, 0xD9};
        arBody.insert(arBody.end(), arJpeg, arJpeg + sizeof(arJpeg));

        std::vector<BYTE> arBlip;
        AppendHeader(arBlip, 0, BLIP_JPEG_INSTANCE, RT_OFFICE_ART_BLIP_JPEG, (_UINT32)arBody.size());
        arBlip.insert(arBlip.end(), arBody.begin(), arBody.end());
        return arBlip;
    }

    // "pic" as a zero-terminated UTF-16LE string, the form of pibName.
    std::vector<BYTE> MakeName()
    {
        return std::vector<BYTE>{'p', 0, 'i', 0, 'c', 0, 0, 0};
    }

    // An OPT record with an inline fillBlip followed by a complex pibName.
    // nBlipLen is the size the fillBlip entry claims for its picture.
    std::vector<BYTE> MakeOpt(const std::vector<BYTE>& arBlip, _UINT32 nBlipLen, const std::vector<BYTE>& arName)
    {
        std::vector<BYTE> arBody;
        AppendUInt16(arBody, PID_FILL_BLIP | FLAG_BLIP_ID | FLAG_COMPLEX);
        AppendUInt32(arBody, nBlipLen);
        AppendUInt16(arBody, PID_PIB_NAME | FLAG_COMPLEX);
        AppendUInt32(arBody, (_UINT32)arName.size());
        arBody.insert(arBody.end(), arBlip.begin(), arBlip.end());
        arBody.insert(arBody.end(), arName.begin(), arName.end());

        std::vector<BYTE> arRecord;
        AppendHeader(arRecord, 3, 2, RT_OFFICE_ART_FOPT, (_UINT32)arBody.size());
        arRecord.insert(arRecord.end(), arBody.begin(), arBody.end());
        return arRecord;
    }
}

class PptInlineFillPictureTest : public ::testing::Test
{
protected:
    std::wstring m_sDir;

    void SetUp() override
    {
        m_sDir = NSDirectory::CreateDirectoryWithUniqueName(NSDirectory::GetTempPath());
        ASSERT_TRUE(NSDirectory::Exists(m_sDir));
    }

    void TearDown() override
    {
        NSDirectory::DeleteDirectory(m_sDir);
    }

    // Reads the record the way the shape container does: the record gets no
    // reader context. Returns false when the record could not be set up.
    bool ReadOpt(const std::vector<BYTE>& arStream, CRecordShapeProperties& oRecord, POLE::uint64& nEnd)
    {
        const std::wstring sFile = m_sDir + FILE_SEPARATOR_STR + L"shape.ppt";
        {
            POLE::Storage oStorage(sFile.c_str());
            if (!oStorage.open(true, true))
                return false;

            POLE::Stream oStream(&oStorage, L"PowerPoint Document", true, (POLE::int64)arStream.size());
            oStream.write(const_cast<BYTE*>(arStream.data()), arStream.size());
            oStream.flush();
            oStorage.close();
        }

        POLE::Storage oStorage(sFile.c_str());
        if (!oStorage.open())
            return false;

        POLE::Stream oStream(&oStorage, L"PowerPoint Document");
        if (oStream.size() != arStream.size())
            return false;

        SRecordHeader oHeader;
        if (!oHeader.ReadFromStream(&oStream))
            return false;

        oRecord.ReadFromStream(oHeader, &oStream);
        nEnd = oStream.tell();
        return true;
    }
};

TEST_F(PptInlineFillPictureTest, PropertyAfterAnInlinePictureIsRead)
{
    const std::vector<BYTE> arBlip = MakeJpegBlip();
    const std::vector<BYTE> arName = MakeName();
    const std::vector<BYTE> arStream = MakeOpt(arBlip, (_UINT32)arBlip.size(), arName);

    CRecordShapeProperties oRecord;
    POLE::uint64 nEnd = 0;
    ASSERT_TRUE(ReadOpt(arStream, oRecord, nEnd));

    ASSERT_EQ(2u, oRecord.m_oProperties.m_arProperties.size());
    const CProperty& oFill = oRecord.m_oProperties.m_arProperties[0];
    EXPECT_EQ(ODRAW::fillBlip, oFill.m_ePID);
    EXPECT_TRUE(oFill.m_bComplex);

    const CProperty& oName = oRecord.m_oProperties.m_arProperties[1];
    EXPECT_EQ(ODRAW::pibName, oName.m_ePID);
    ASSERT_EQ(arName.size(), oName.m_lValue);
    ASSERT_NE(nullptr, oName.m_pOptions);
    EXPECT_EQ(arName, std::vector<BYTE>(oName.m_pOptions, oName.m_pOptions + oName.m_lValue));

    EXPECT_EQ(arStream.size(), nEnd);
}

// The fillBlip entry claims more bytes than the record holds: the record reader
// must not stop, and it still ends at the record's end.
TEST_F(PptInlineFillPictureTest, InlinePictureLongerThanTheRecordIsSkipped)
{
    const std::vector<BYTE> arBlip = MakeJpegBlip();
    std::vector<BYTE> arStream = MakeOpt(arBlip, 0x7FFFFFF0, MakeName());
    const size_t nRecordEnd = arStream.size();
    arStream.insert(arStream.end(), 64, 0x41);

    CRecordShapeProperties oRecord;
    POLE::uint64 nEnd = 0;
    ASSERT_TRUE(ReadOpt(arStream, oRecord, nEnd));

    ASSERT_EQ(2u, oRecord.m_oProperties.m_arProperties.size());
    EXPECT_EQ(nRecordEnd, nEnd);
}
