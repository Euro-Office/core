/*
 * (c) Copyright Ascensio System SIA 2010-2021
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

#include "PCDIAddlInfo.h"

using namespace XLS;

namespace XLSB
{

    PCDIAddlInfo::PCDIAddlInfo()
    {
    }

    PCDIAddlInfo::PCDIAddlInfo(XLS::CFRecord& record)
    {
        PCDIAddlInfo::load(record);
    }

    PCDIAddlInfo::~PCDIAddlInfo()
    {
    }

    BiffStructurePtr PCDIAddlInfo::clone()
    {
        return BiffStructurePtr(new PCDIAddlInfo(*this));
    }

    void PCDIAddlInfo::load(XLS::CFRecord& record)
    {
        _UINT16 flags = 0;
        _INT32  value = 0;
        record >> flags;

        fGhost         = GETBIT(flags, 0);
        fFmla          = GETBIT(flags, 1);
        fCaption       = GETBIT(flags, 2);

        if(fCaption)
            record >> stCaption;

        cIMemProps = 0;
        record >> cIMemProps;

        // The count comes from the file: read at most the indexes that fit in the rest of the record (4 bytes each).
        for(size_t i = 0; i < cIMemProps && record.getRdPtr() + 4 <= record.getDataSize(); ++i)
        {
            record >> value;
            rgIMemProps.push_back(value);
        }
        // The item's cp attribute is taken from the count: keep it equal to the indexes read.
        cIMemProps = static_cast<_UINT32>(rgIMemProps.size());

    }

	void PCDIAddlInfo::save(XLS::CFRecord& record)
	{
		_UINT16 flags = 0;

		SETBIT(flags, 0, fGhost)
		SETBIT(flags, 1, fFmla)
		SETBIT(flags, 2, fCaption)

		record << flags;

		if (fCaption)
			record << stCaption;

		cIMemProps = rgIMemProps.size();

		record << cIMemProps;

		for (auto& item : rgIMemProps)
		{
			record << item;
		}

	}

} // namespace XLSB

