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

#include "utils.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <vector>

#if defined(_WIN32) || defined(_WIN64)
    #ifndef min
    #define min(a,b) (((a)<(b))?(a):(b))
    #endif
    #ifndef max
    #define max(a,b) (((a)>(b))?(a):(b))
    #endif
    #include <windows.h>
    #include <gdiplus.h>
    #undef min
    #undef max
	#pragma comment(lib, "gdiplus.lib")
#endif

#include "../../DesktopEditor/raster/BgraFrame.h"
#include "../../DesktopEditor/common/File.h"
#include "../Reader/Converter/measuredigits.h"

namespace _graphics_utils_
{
	bool GetResolution(const wchar_t* fileName, double & Width, double &Height) //px
	{
		NSFile::CFileBinary file;
		if (!file.OpenFile(fileName)) return false;

		long file_size = file.GetFileSize();
		file.CloseFile();

		if (file_size < 1) return false;
        bool result = false;

		try
		{
			CBgraFrame image;
			result = image.OpenFile(fileName, 0);
			if (result)
			{
				Width = image.get_Width();
				Height = image.get_Height();

				result = true;
			}
		}
		catch (...)
		{
			result = false;
		}

		if (!result)
        {
#if defined(_WIN32) || defined(_WIN64)
            Gdiplus::GdiplusStartupInput gdiplusStartupInput;
            ULONG_PTR gdiplusToken=0;
            Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

            Gdiplus::Bitmap *file = new Gdiplus::Bitmap(fileName,false);
            if ((file) && (file->GetLastStatus()==Gdiplus::Ok))
            {
                    Height = file->GetHeight();
                    Width  = file->GetWidth();

                    double dpi_x = file->GetHorizontalResolution();
                    double dpi_y = file->GetVerticalResolution();

                    if (dpi_x <1 ) dpi_x = 96;
                    if (dpi_y <1 ) dpi_y = 96;

                    Height = Height *72. / dpi_y;
                    Width = Width * 72. /dpi_x;

                    result = true;
                    delete file;
            }
            Gdiplus::GdiplusShutdown(gdiplusToken);
#endif
        }
		return result;
	}
	std::pair<double, double> calculate_size_symbol_win(std::wstring name, double size, bool italic, bool bold, std::wstring test_str)
	{
		std::pair<double, double> result = std::make_pair(7., 8.);

#if !defined(_WIN32) && !defined(_WIN64)
		// Parameters are only consumed by the GDI+ implementation below.
		(void)name; (void)size; (void)italic; (void)bold; (void)test_str;
#endif
#if defined(_WIN32) || defined(_WIN64)
		Gdiplus::GdiplusStartupInput gdiplusStartupInput;
		ULONG_PTR gdiplusToken=0;
		Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);
		////
		bool to_one_char = false;
		if (test_str.empty())
		{
			test_str = L"0123456789";
			to_one_char = true;
		}

		int style = Gdiplus::FontStyleRegular;
		if (bold && italic)	style = Gdiplus::FontStyleBoldItalic;
		else if (bold)		style = Gdiplus::FontStyleBold;
		else if (italic)	style = Gdiplus::FontStyleItalic;

		Gdiplus::Graphics * gr = new Gdiplus::Graphics(GetWindowDC(NULL));
		if (gr)
		{
			Gdiplus::Font *font = new Gdiplus::Font(name.c_str(),size,style);
			if (font)
			{

				Gdiplus::SizeF layout;
					
				Gdiplus::RectF bound;
				Gdiplus::Status res = gr->MeasureString(test_str.c_str(),test_str.length(),font,layout,&bound);

				if (res == 0)
				{
					result.first = (bound.Width - 2);
					result.second = (bound.Height - 2);
				}
				if (to_one_char)
				{
					result.first /= test_str.length();
				}

				//normalize to dpi = 96;
				double dpiX = gr->GetDpiX();
				double dpiY = gr->GetDpiY();

				result.first = result.first * 96./ dpiX;
				result.second = result.second * 96. / dpiY;

				delete font;
			}
			delete gr;
		}
		Gdiplus::GdiplusShutdown(gdiplusToken);
#endif
		return result;
	}
	std::pair<double, double> calculate_size_symbol_asc(std::wstring name, double size, bool /*italic*/, bool /*bold*/, NSFonts::IApplicationFonts *appFonts)
	{
		if (name.empty())
			name = L"Calibri";

		std::pair<double, double> val = cpdoccore::utils::GetMaxDigitSizePixels(name, size, 96., 0 , appFonts);

        return val;
	}
};

namespace _doc_props_utils_
{
	namespace
	{
		bool read_digits(const std::wstring & s, size_t & pos, size_t count, int & value)
		{
			if (pos + count > s.size()) return false;
			value = 0;
			for (size_t i = 0; i < count; ++i)
			{
				const wchar_t c = s[pos + i];
				if (c < L'0' || c > L'9') return false;
				value = value * 10 + (c - L'0');
			}
			pos += count;
			return true;
		}
		bool read_char(const std::wstring & s, size_t & pos, wchar_t c)
		{
			if (pos >= s.size() || s[pos] != c) return false;
			++pos;
			return true;
		}
	}

	std::wstring w3cdtf_date(const std::wstring & value)
	{
		const size_t first = value.find_first_not_of(L" \t\r\n");
		if (first == std::wstring::npos) return L"";
		const std::wstring s = value.substr(first, value.find_last_not_of(L" \t\r\n") - first + 1);

		size_t pos = 0;
		int year = 0, month = 0, day = 0;
		if (!read_digits(s, pos, 4, year) || !read_char(s, pos, L'-') || !read_digits(s, pos, 2, month)
			|| !read_char(s, pos, L'-') || !read_digits(s, pos, 2, day))
			return L"";
		if (year < 1601 || year > 9999 || month < 1 || month > 12 || day < 1) return L"";
		const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
		const int days_in_month[12] = { 31, leap ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		if (day > days_in_month[month - 1]) return L"";

		const std::wstring date = s.substr(0, pos);
		if (pos == s.size()) return date + L"T00:00:00Z";

		int hour = 0, minute = 0, second = 0;
		if (!read_char(s, pos, L'T') || !read_digits(s, pos, 2, hour) || !read_char(s, pos, L':')
			|| !read_digits(s, pos, 2, minute) || !read_char(s, pos, L':') || !read_digits(s, pos, 2, second))
			return L"";
		if (hour > 23 || minute > 59 || second > 59) return L"";
		const std::wstring time = s.substr(date.size() + 1, 8);

		if (pos < s.size() && (s[pos] == L'.' || s[pos] == L','))
		{
			const size_t fraction = ++pos;
			while (pos < s.size() && s[pos] >= L'0' && s[pos] <= L'9') ++pos;
			if (pos == fraction) return L"";
		}

		std::wstring zone = L"Z";
		if (pos < s.size() && s[pos] == L'Z')
		{
			++pos;
		}
		else if (pos < s.size() && (s[pos] == L'+' || s[pos] == L'-'))
		{
			const size_t start = pos++;
			int zone_hour = 0, zone_minute = 0;
			if (!read_digits(s, pos, 2, zone_hour) || !read_char(s, pos, L':') || !read_digits(s, pos, 2, zone_minute)
				|| zone_hour > 14 || zone_minute > 59 || (zone_hour == 14 && zone_minute != 0))
				return L"";
			zone = s.substr(start, pos - start);
		}
		if (pos != s.size()) return L"";

		return date + L"T" + time + zone;
	}

	std::wstring shortest_number(double value)
	{
		if (!std::isfinite(value)) return L"";
		for (int precision = 1; precision <= 17; ++precision)
		{
			std::wostringstream scientific;
			scientific.imbue(std::locale::classic());
			scientific << std::scientific << std::setprecision(precision - 1) << value;

			std::wistringstream back(scientific.str());
			back.imbue(std::locale::classic());
			double read = 0;
			if (!(back >> read) || read != value)
				continue;

			const std::wstring text = scientific.str();
			const int exponent = std::stoi(text.substr(text.find(L'e') + 1));
			const bool whole = std::fabs(value) < 9007199254740992.0 && value == std::floor(value);
			if (!whole && (exponent <= -15 || exponent >= 15))
				return text;

			std::wostringstream fixed;
			fixed.imbue(std::locale::classic());
			fixed << std::fixed << std::setprecision(whole ? 0 : (std::max)(0, precision - 1 - exponent)) << value;
			return fixed.str();
		}
		return L"";
	}
}
