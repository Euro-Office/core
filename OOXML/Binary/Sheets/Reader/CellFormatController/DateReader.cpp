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

#include "DateReader.h"
#include "LocalInfo.h"

#include <set>
#include <string>
#include <vector>
#include <cmath>
#include <cwctype>
#include <regex>

const auto NonDatecellLimit = 1000;
const auto MaxDateLength = 32;
const auto MinDateLength = 5;

// Excel counts 1900 as a leap year: 1900-02-28 is 59, 1900-02-29 is 60, 1900-03-01 is 61
static bool isLeapYear(int year)
{
    return year == 1900 || (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

// month is 1 to 12
static int getDaysInMonth(int year, int month)
{
    static const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return daysInMonth[month - 1] + (month == 2 && isLeapYear(year) ? 1 : 0);
}

static bool matchIsoDate(const std::wstring &date, std::wsmatch &match)
{
    static const std::wregex iso_regex(
    LR"(^(\d{4})-(\d{2})-(\d{2})(?:[T ](\d{2}):(\d{2})(?::(\d{2})(?:\.(\d{1,3}))?)?(?:(Z)|([+-])(\d{2})(?::?(\d{2}))?)?)?$)"                        // timezone: Z or ±h:min
    );
    return std::regex_match(date, match, iso_regex);
}

// false if the date or the time does not exist
static bool readIsoDate(const std::wsmatch &match, tm &result)
{
    auto number = [&match](size_t group) { return match[group].matched ? std::stoi(match[group]) : 0; };

    int year = number(1), month = number(2), day = number(3);
    if (month < 1 || month > 12 || day < 1 || day > getDaysInMonth(year, month))
        return false;

    const int hour = number(4), min = number(5), sec = number(6);
    // 24:00:00 is the end of the day
    if (min > 59 || sec > 59 || hour > 24 || (hour == 24 && (min > 0 || sec > 0)))
        return false;

    const int offsetHours = number(10), offsetMins = number(11);
    if (offsetHours > 23 || offsetMins > 59)
        return false;

    // local time = UTC + offset
    int minutes = hour * 60 + min;
    if (match[9].matched)
        minutes += (match[9] == L"-" ? 1 : -1) * (offsetHours * 60 + offsetMins);

    const int minutesInDay = 24 * 60;
    if (minutes < 0)
    {
        minutes += minutesInDay;
        if (--day < 1)
        {
            if (--month < 1)
            {
                month = 12;
                --year;
            }
            day = getDaysInMonth(year, month);
        }
    }
    else if (minutes >= minutesInDay)
    {
        minutes -= minutesInDay;
        if (++day > getDaysInMonth(year, month))
        {
            day = 1;
            if (++month > 12)
            {
                month = 1;
                ++year;
            }
        }
    }

    result = {};
    result.tm_year = year - 1900;
    result.tm_mon = month - 1;
    result.tm_mday = day;
    result.tm_hour = minutes / 60;
    result.tm_min = minutes % 60;
    result.tm_sec = sec;
    return true;
}

DateReader::DateReader(_INT32 lcid):lcid_{lcid}
{}

bool DateReader::GetDigitalDate(const std::wstring &date, double &result, bool &Hasdate, bool &Hastime)
{

    tm time = {};
    if(date.size() > MaxDateLength || date.size() < MinDateLength)
    {
        cellCounter_++;
        return false;
    }
    ///if no dates were found in n cells, stop searching for them
    if(!dateFound_ && cellCounter_ > NonDatecellLimit)
        return false;
    std::wsmatch match;
    if(!matchIsoDate(date, match))
    {
        if(!parseLocalDate(date, time, Hasdate, Hastime ))
        {
            cellCounter_++;
            return false;
        }
    }
    else
    {
        if(!readIsoDate(match, time))
        {
            cellCounter_++;
            return false;
        }
        //day 0 with a time is a time without a date
        if(match[4].matched && time.tm_year == -1 && time.tm_mon == 11 && time.tm_mday == 30)
            time.tm_year = time.tm_mon = time.tm_mday = 0;
        //the date system covers the years 1900 to 9999
        else if(time.tm_year < 0 || time.tm_year > 9999 - 1900)
        {
            cellCounter_++;
            return false;
        }
    }

    const double timePart = getStandartTime(time);
    dateFound_ = true;
    //time without date
    if(time.tm_year == 0 && time.tm_mday == 0 && time.tm_mon == 0)
    {
        result = timePart;
        Hasdate = false;
        Hastime = true;
        return true;
    }
    result = getStandartDate(time) + timePart;
    Hasdate = true;
    Hastime = time.tm_hour != 0 || time.tm_min != 0 || time.tm_sec != 0;
    return true;
}

bool DateReader::GetDateCellValue(const std::wstring &date, double &result, bool &Hasdate, bool &Hastime)
{
    //Excel can write 16 or 17 fraction digits (01:34:00.00000000000154875); digits after the ninth are below a
    //nanosecond and are ignored. At most 20 digits: std::regex recurses once per repeated character, so an
    //unbounded run of digits could exhaust the stack
    static const std::wregex fraction_regex(LR"(((?:\d{4}-\d{2}-\d{2}[T ])?\d{1,2}:(\d{2}):(\d{2}))\.(\d{1,9})\d{0,11}(Z|[+-]\d{2}(?::?\d{2})?)?)");
    std::wsmatch match;
    if(!std::regex_match(date, match, fraction_regex))
        return GetDigitalDate(date, result, Hasdate, Hastime);

    //the locale parser counts 60 minutes or seconds as the next hour or minute
    if(std::stoi(match[2]) > 59 || std::stoi(match[3]) > 59)
        return false;
    if(!GetDigitalDate(match[1].str() + match[5].str(), result, Hasdate, Hastime))
        return false;
    const double fraction = std::stoi(match[4]) / std::pow(10.0, match[4].length());
    result += fraction / 86400;
    Hastime = Hastime || fraction != 0;
    return true;
}

bool tryGetInt(std::vector<wchar_t> &data, _INT32 &value)
{
    try
    {
        value  = std::stoi(std::wstring(data.begin(), data.end()));
        return true;
    }
     catch (std::exception)
    {
        return false;
    }
}


enum class DateElemTypes : unsigned char
{
    none = 0,
    letter,
    digit,
    delimiter,
    space
};

enum class ParsingElem : unsigned char
{
    none = 0,
    date,
    time
};


void SetDateElem(tm &result, _INT32 value, const std::wstring datePattern,  bool &day, bool &month, bool &year, bool &Berror)
{
	_INT16 Partscount = day + month + year;
    for(auto dateFmtPart : datePattern)
    {
        if((dateFmtPart == L'0' || dateFmtPart == L'1') && !day && value <= 31)
        {
            day = true;
            result.tm_mday = value;
            return;
        }
        else if((dateFmtPart == L'2' || dateFmtPart == L'3') && !month && value <= 12)
        {
            month = true;
            result.tm_mon = value;
            return;
        }
        else if((dateFmtPart == L'4' || dateFmtPart == L'5') && !year)
        {
            year = true;
            result.tm_year = value;
            return;
        }
		if(Partscount)
		{
			Partscount--;
		}
		else
		{
			 Berror = true;
			 break;
		}
    }
    Berror = true;
}

void SetTimeElem(tm &result, _INT32 value, bool &BHour, bool &bMin,  bool &bSec, bool &Berror)
{
    if(!BHour)
    {
        result.tm_hour = value;
        BHour = true;
    }
    else if (!bMin)
    {
        result.tm_min = value;
        bMin = true;
    }
    else if (!bSec)
    {
        result.tm_sec = value;
        bSec = true;
    }
    else
        Berror = true;
}

std::wstring spaceCut(const std::wstring &str)
{
        auto first = str.find_first_not_of(L' ');
        if (first == std::wstring::npos) return L"";
        auto last = str.find_last_not_of(' ');
        return str.substr(first, last - first + 1);
}

std::set<wchar_t> separators = {L'.', L'/', L'-', L':'};

bool DateReader::parseLocalDate(const std::wstring &date, tm &result, bool &Hasdate, bool &Hastime)
{
    bool bError = false;
    auto locInf = lcInfo::getLocalInfo(lcid_);
    ParsingElem parsingNow = ParsingElem::none;
    auto cutteddateStr =  spaceCut(date);

    //The time separator differs only in a few locales
    wchar_t timeSeparator = L':';
    if(lcid_ == 1035 || lcid_ == 11)
        timeSeparator = L'.';

    //flags of assembled date parts
    bool bSec = false;
    bool bMin = false;
    bool bHour = false;
    bool BDay = false;
    bool Bmonth = false;
    bool Byear = false;

    DateElemTypes CurrentElementType = DateElemTypes::none;
    std::vector<wchar_t> StringBuf;

    //parse the date character by character
    for(auto i = 0; i < cutteddateStr.length(); i++)
    {
        auto charElement = cutteddateStr.at(i);
        DateElemTypes elementType;
        if(charElement == L' ' || charElement == L' ')
            elementType = DateElemTypes::space;
        else if(charElement >= L'0' && charElement<= L'9')
            elementType = DateElemTypes::digit;
        else if(separators.find(charElement) != separators.end())
            elementType = DateElemTypes::delimiter;
        else
            elementType = DateElemTypes::letter;
        if(CurrentElementType == DateElemTypes::none)//first pass
        {
            StringBuf.push_back(charElement);
        }
        else
        {
            if(CurrentElementType == elementType)
            {
                //checking the validity of date element sizes
                if((elementType == DateElemTypes::digit && StringBuf.size() < 4) ||
                   (elementType == DateElemTypes::letter && StringBuf.size() < 9))
                {
                    StringBuf.push_back(charElement);
                }
                else if(elementType == DateElemTypes::space)
                {
                }
                else
                {
                    bError = true;
                }
            }
            else
            {
                if(CurrentElementType == DateElemTypes::digit && elementType == DateElemTypes::delimiter)
                {
                    if(timeSeparator != locInf.DateSeparator[0])
                    {
                        //parse part of date
                        _INT32 datePart;
                        if(!tryGetInt(StringBuf, datePart))
                        {
                            return false;
                        }
                        StringBuf.clear();
                        if(charElement == timeSeparator)
                        {
                            Hastime = true;
                            parsingNow = ParsingElem::time;
                            SetTimeElem(result, datePart, bHour, bMin, bSec, bError);
                        }
                        else
                        {
                            Hasdate = true;
                            parsingNow = ParsingElem::date;
                            SetDateElem(result, datePart, locInf.ShortDatePattern, BDay, Bmonth, Byear, bError);
                        }

                    }
                    ///todo option when both date and time are separated by "."
                }
                if(CurrentElementType == DateElemTypes::letter && elementType == DateElemTypes::delimiter)
                {
                    if(!parseAmPm(StringBuf, result))
                    {
                        if(parseMonthName(StringBuf, result))
                            Bmonth = true;
                        else
                            bError = true;
                    }
                    StringBuf.clear();
                }
                else if((CurrentElementType == DateElemTypes::delimiter || CurrentElementType == DateElemTypes::space) && elementType != DateElemTypes::space)
                {
                    //just add to the buffer what was behind the separator
                    StringBuf.push_back(charElement);
                }
                else if(elementType== DateElemTypes::space)
                {
                    if(CurrentElementType == DateElemTypes::digit)
                    {
                        _INT32 datePart;
                        if(!tryGetInt(StringBuf, datePart))
                        {
                            return false;
                        }
                        StringBuf.clear();
                        if(parsingNow == ParsingElem::time)
                        {
                            SetTimeElem(result, datePart, bHour, bMin, bSec, bError);
                            parsingNow = ParsingElem::none;
                        }
                        else if (parsingNow == ParsingElem::date)
                            SetDateElem(result, datePart, locInf.ShortDatePattern, BDay, Bmonth, Byear, bError);
                        else
                        {
                            Hasdate = true;
                            parsingNow = ParsingElem::date;
                            SetDateElem(result, datePart, locInf.ShortDatePattern, BDay, Bmonth, Byear, bError);
                        }
                     }
                    if(CurrentElementType == DateElemTypes::letter)
                    {
                        // if it isn't am pm then only the name of the month can be alphabetic in the date
                        if(!parseAmPm(StringBuf, result))
                        {
                            if(parseMonthName(StringBuf, result))
                                Bmonth = true;
                            else
                                bError = true;
                        }
                       StringBuf.clear();
                    }
                }
                else if(elementType == DateElemTypes::letter)
                {
                    //invalid date
                    bError = true;
                }
                //analyze the assembled element
            }
        }
        CurrentElementType = elementType;

        if(bError)
            return false;
    }
    //analyze the last element in the buffer
    if(parsingNow == ParsingElem::date)
    {
        if(CurrentElementType == DateElemTypes::digit)
        {
            _INT32 datePart;
            if(!tryGetInt(StringBuf, datePart))
            {
                return false;
            }
           SetDateElem(result, datePart, locInf.ShortDatePattern, BDay, Bmonth, Byear, bError);
        }
		else if(CurrentElementType == DateElemTypes::letter)
		{
			if(!parseMonthName(StringBuf, result))
				return false;
		}
    }
    else
    {
        if(CurrentElementType == DateElemTypes::digit)
        {
            _INT32 datePart;
            if(!tryGetInt(StringBuf, datePart))
            {
                return false;
            }
            SetTimeElem(result, datePart, bHour, bMin, bSec, bError);
        }
        else if(CurrentElementType == DateElemTypes::letter)
        {
            if(!parseAmPm(StringBuf, result))
            {
                parseMonthName(StringBuf, result); // the element is consumed either way
            }
            StringBuf.clear();
        }
    }
    //normalize the year if there is one
    if(Hasdate)
    {
        result.tm_mon--;
        result.tm_year = normalizeYear(result.tm_year);
    }
    if((!Hasdate && !Hastime) || bError)
        return false;

    return true;
}
bool DateReader::parseIsoDate(const std::wstring &date, tm &result)
{
    std::wsmatch match;
    return matchIsoDate(date, match) && readIsoDate(match, result);
}

double DateReader::getStandartTime(tm date)
{
    if(date.tm_hour == 24)
        date.tm_hour = 0;
    return (date.tm_sec + (60 * date.tm_min) + (3600*date.tm_hour)) / 86400.0;
}

_INT32 DateReader::getStandartDate(tm date)
{
       // the locale parser leaves -1 without a month: from 1970 on this counts back into the year before, as mktime does
       if (date.tm_year >= 70) {
           for (; date.tm_mon < 0; date.tm_mon += 12)
               date.tm_year--;
       }

       const int currentYear = date.tm_year + 1900;
       long days = 0;

       // Add the number of days for previous years
       for (int year = 1900; year < currentYear; ++year) {
           days += isLeapYear(year) ? 366 : 365;
       }
       for (int year = currentYear; year < 1900; ++year) {
           days -= isLeapYear(year) ? 366 : 365;
       }

       // Add the number of days before the start of the current year
       for (int month = 1; month <= date.tm_mon; ++month) {
           days += getDaysInMonth(currentYear, month);
       }

       // Add the number of days of the current month
       days += date.tm_mday;

       return days;
}

_INT32 DateReader::normalizeYear(_INT32 year)
{
    // full year
    if(year >= 1900)
        return year - 1900;
    else if (year < 69)
        return 100 + year;
    else
        return year;
}

bool DateReader::parseAmPm(std::vector<wchar_t> &stringBuf, tm &date)
{
    for(auto bufelemPos = 0; bufelemPos < stringBuf.size(); bufelemPos++)
        stringBuf[bufelemPos] = std::towlower(stringBuf[bufelemPos]);
    std::wstring timePostfix(stringBuf.begin(), stringBuf.end());
    if(timePostfix == L"pm")
    {
        date.tm_hour += 12;
    }
    if(timePostfix== L"am" || timePostfix == L"pm")
        return true;
    return false;
}

bool DateReader::parseMonthName(std::vector<wchar_t> &stringBuf, tm &date)
{
    auto locInf = lcInfo::getLocalInfo(lcid_);
    if(stringBuf.at(stringBuf.size()-1) == '.')
        stringBuf.pop_back();
    std::wstring monthName(stringBuf.begin(), stringBuf.end());

    bool isShort = false;
    if(monthName.size() <= locInf.MonthAbrvLen)
        isShort = true;
    auto monthindex = locInf.GetMonthNumber(monthName, isShort)+ 1;
    if(monthindex <= 0)
        return false;
    if(date.tm_mon != 0 && date.tm_mday == 0)
        date.tm_mday = date.tm_mon;
    date.tm_mon = monthindex;
    return true;
}
