/*
 * Copyright (C) Ascensio System SIA, 2009-2026
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation, together with the
 * additional terms provided in the LICENSE file.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
 * details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
 *
 * You can contact Ascensio System SIA by email at info@onlyoffice.com
 * or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
 * LV-1050, Latvia, European Union.
 *
 * The interactive user interfaces in modified versions of the Program
 * are required to display Appropriate Legal Notices in accordance with
 * Section 5 of the GNU AGPL version 3.
 *
 * No trademark rights are granted under this License.
 *
 * All non-code elements of the Product, including illustrations,
 * icon sets, and technical writing content, are licensed under the
 * Creative Commons Attribution-ShareAlike 4.0 International License:
 * https://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 * This license applies only to such non-code elements and does not
 * modify or replace the licensing terms applicable to the Program's
 * source code, which remains licensed under the GNU Affero General
 * Public License v3.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */

#include "xlsx_complex_number_format.h"
#include "../../../OOXML/Base/Unit.h"

#include <cwctype>
#include <vector>

namespace cpdoccore {
namespace oox {

namespace
{
// The Excel condition of a style:map condition without blanks, "value()!=0" -> "<>0", "value()>100" -> ">100";
// empty when the condition is not "value()" followed by a comparison and a plain decimal number.
std::wstring excel_condition(const std::wstring & condition)
{
    static const std::wstring prefix = L"value()";
    if (condition.compare(0, prefix.size(), prefix) != 0)
        return L"";

    static const std::pair<const wchar_t *, const wchar_t *> operators[] = {
        {L">=", L">="}, {L"<=", L"<="}, {L"!=", L"<>"}, {L"<>", L"<>"}, {L"==", L"="},
        {L">", L">"}, {L"<", L"<"}, {L"=", L"="}};

    for (const auto & op : operators)
    {
        const std::wstring odf(op.first);
        if (condition.compare(prefix.size(), odf.size(), odf) != 0)
            continue;

        std::wstring number = condition.substr(prefix.size() + odf.size());
        if (!number.empty() && number[0] == L'+')
            number.erase(0, 1);

        size_t pos = (!number.empty() && number[0] == L'-') ? 1 : 0;
        size_t digits = 0;
        bool point = false;
        for (; pos < number.size(); ++pos)
        {
            if (std::iswdigit(number[pos]))
                ++digits;
            else if (number[pos] == L'.' && !point)
                point = true;
            else
                return L"";
        }
        return digits > 0 ? std::wstring(op.second) + number : L"";
    }
    return L"";
}
}

class complex_number_format::Impl
{
public:
    std::wstring result_value()
    {
        // A map condition other than >0, >=0, <0, <=0, =0 has no place among positive;negative;zero. Excel
        // conditions take at most two sections, which then come in map order with the main style last, as
        // LibreOffice reads such maps: "value()!=0" -> "[<>0]0;"zero"".
        if (unknown_condition_ && conditions_expressible_ && !conditional_.empty() && conditional_.size() <= 2)
        {
            std::wstring result;
            for (const std::pair<std::wstring, std::wstring> & section : conditional_)
            {
                if (!result.empty())
                    result += L";";
                result += L"[" + section.first + L"]" + section.second;
            }
            if (!default_.empty())
                result += L";" + default_;
            return result;
        }

        std::wstring positive = (!positive_.empty() ? positive_ : default_);
        std::wstring negative = (!negative_.empty() ? negative_ : default_);
        std::wstring zero = (!zero_.empty() ? zero_ : default_);

        if (zero == positive && zero == negative)
        {
            return positive;
        }

        return positive + L";" + negative + (!zero.empty() ? (L";" + zero) : std::wstring(L""));        
    }

    void add_format(std::wstring const & condition, std::wstring const & format)
    {
        // The condition without blanks, in one pass: replace_all moved the rest of the string for every blank it removed,
        // which took minutes for a condition with millions of spaces.
        std::wstring c;
        c.reserve(condition.size());
        for (wchar_t ch : XmlUtils::GetLower(condition))
        {
            if (ch != L' ' && ch != L'\t')
                c += ch;
        }

        if (L"" != c)
        {
            const std::wstring excel = excel_condition(c);
            if (excel.empty())
                conditions_expressible_ = false;
            else
                conditional_.push_back(std::make_pair(excel, format));
        }

        if (L"" == c)
        {
            default_ = format;
        }
        else if (L"value()>0" == c)
        {
            positive_ = format;               
        } 
        else if (L"value()>=0" == c)
        {
            positive_ = format;
            zero_ = format;
        }
        else if (L"value()<=0" == c)
        {
            negative_ = format;
            zero_ = format;
        }
        else if (L"value()<0" == c)
        {
            negative_ = format;
        }
        else if (L"value()=0" == c)
        {
            zero_ = format;
        }
        else
        {
            unknown_condition_ = true;
            default_ = format; // used when the conditions do not fit Excel's conditional sections
        }
    }

private:
    // Every map in order as an Excel condition and its format.
    std::vector<std::pair<std::wstring, std::wstring>> conditional_;
    bool unknown_condition_ = false;
    bool conditions_expressible_ = true;

    std::wstring default_;
    std::wstring positive_;
    std::wstring negative_;
    std::wstring zero_;
};

complex_number_format::complex_number_format() : impl_(new Impl())
{}

complex_number_format::~complex_number_format()
{
}

void complex_number_format::reset()
{
    impl_.reset(new Impl());
}

std::wstring complex_number_format::result_value()
{
    return impl_->result_value();
}

void complex_number_format::add_format(std::wstring const & condition, std::wstring const & format)
{
    return impl_->add_format(condition, format);
}

}
}
