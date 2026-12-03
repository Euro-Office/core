/*
 * (c) Copyright Ascensio System SIA 2010-2023
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation. In accordance with
 * Section 7(a) of the GNU AGPL its Section 15 shall be amended to the effect
 * that Ascensio System SIA expressly excludes the warranty of non-infringement
 * of any third-party rights.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR  PURPOSE. For
 * details, see the GNU AGPL at: http://www.gnu.org/licenses/agpl-3.0.html
 *
 * The  interactive user interfaces in modified source and object code versions
 * of the Program must display Appropriate Legal Notices, as required under
 * Section 5 of the GNU AGPL version 3.
 *
 * All the Product's GUI elements, including illustrations and icon sets, as
 * well as technical writing content are licensed under the terms of the
 * Creative Commons Attribution-ShareAlike 4.0 International. See the License
 * terms at http://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 */

#include "LPByteBuf.h"

using namespace XLS;

namespace XLSB
{
    LPByteBuf::LPByteBuf()
    {
    }

    LPByteBuf::LPByteBuf(XLS::CFRecord& record)
    {
        LPByteBuf::load(record);
    }

    LPByteBuf::~LPByteBuf()
    {

    }

    BiffStructurePtr LPByteBuf::clone()
    {
        return BiffStructurePtr(new LPByteBuf(*this));
    }
	void LPByteBuf::SetBase64(const std::wstring& value)
	{
		const std::string data(value.begin(), value.end());
		BYTE* bytes = nullptr;
		int length = 0;
		rgbData.clear();
		if (NSFile::CBase64Converter::Decode(data.c_str(), static_cast<int>(data.size()), bytes, length) && bytes &&
			length > 0)
			rgbData.assign(bytes, bytes + length);
		delete[] bytes;
		cbLength = static_cast<_UINT32>(rgbData.size());
	}
	std::wstring LPByteBuf::GetBase64()
	{
		if (rgbData.empty()) return L"";
		
		int nLength = 0;
		char *pData = nullptr;
		std::string result;

		NSFile::CBase64Converter::Encode(rgbData.data(), rgbData.size(), pData, nLength, NSBase64::B64_BASE64_FLAG_NOCRLF);
		if (pData)
		{
			result = std::string(pData, nLength);
			delete[]pData; pData = nullptr;
		}
		return std::wstring(result.begin(), result.end());
	}
	void LPByteBuf::load(XLS::CFRecord& record)
    {
        record >> cbLength;

        BYTE val;

        for(int i = 0; i < cbLength; ++i)
        {
            record >> val;
            rgbData.push_back(val);
        }
    }
    void LPByteBuf::save(XLS::CFRecord& record)
    {
        record << cbLength;
        for(auto i:rgbData)
        {
            record << i;
        }
    }
} // namespace XLSB

