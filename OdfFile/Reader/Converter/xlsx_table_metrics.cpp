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
#include "xlsx_table_metrics.h"

#include <cmath>
#include <vector>

namespace cpdoccore {
namespace oox 
{

struct region
{
    region(int sCell, double sPos, int c, double l, double fPos, double fl) : start_cell(sCell),
        start_pos(sPos),
        count(c),
        length(l),
        full_start_pos(fPos),
        full_length(fl)
    {}

    int start_cell;
    double start_pos;
    int count;
    double length;
    double full_start_pos;	// start_pos and length with hidden cells at their full size
    double full_length;
};

class regions
{
public:
    // max_cell: index of the last cell (row or column) an XLSX sheet can hold
    explicit regions(int max_cell) : next_cell_(0), next_pos_(0), next_full_pos_(0), max_cell_(max_cell)
    {}

public:
    void add(int count, double length_pt, bool hidden = false)
    {
        const double visible_pt = hidden ? 0.0 : length_pt;
        region_.push_back(region(next_cell_, next_pos_, count, visible_pt, next_full_pos_, length_pt));
        next_cell_ += count;
        next_pos_ += count * visible_pt;
        next_full_pos_ += count * length_pt;
    }
    // Position of the start of a cell, hidden cells at their full size
    double search_full(int cell)
    {
        if (cell <= 0 || region_.empty())
            return 0;
        for (size_t i = 0; i < region_.size(); i++)
        {
            const region & r = region_[i];
            if (cell <= r.start_cell + r.count)
                return r.full_start_pos + (cell - r.start_cell) * r.full_length;
        }
        const region & last_r = region_.back();
        return last_r.full_start_pos + (cell - last_r.start_cell) * last_r.full_length;
    }
    // Cell and offset of a position, hidden cells at their full size
    std::pair<int, double> search_full(double pos)
    {
        if (!(pos >= 0)) // also NaN
            pos = 0;
        for (size_t i = 0; i < region_.size(); i++)
        {
            const region & r = region_[i];
            if (r.full_length > 0 && pos < r.full_start_pos + r.count * r.full_length)
            {
                const int cell = (int)((pos - r.full_start_pos) / r.full_length);
                double offset = pos - r.full_start_pos - cell * r.full_length;
                if (offset < 0)
                    offset = 0;
                return std::pair<int, double>(r.start_cell + cell, offset);
            }
        }
        if (region_.empty())
            return std::pair<int, double>(0, pos);

        const region & last_r = region_.back();
        const int last_cell = last_r.start_cell + last_r.count;
        const double diff = pos - (last_r.full_start_pos + last_r.count * last_r.full_length);
        if (last_r.full_length <= 0)
            return std::pair<int, double>(last_cell, diff > 0 ? diff : 0);

        // A position past the last cell of the sheet ends at the far edge of that cell, as LibreOffice exports it.
        // Checked before the conversion to int, which would overflow for a position far outside the sheet.
        const double cells = diff / last_r.full_length;
        if (!(cells < (double)max_cell_ - last_cell + 1))
            return std::pair<int, double>(max_cell_, last_r.full_length);

        const int cell = (int)cells;
        double offset = diff - cell * last_r.full_length;
        if (offset < 0)
            offset = 0;
        return std::pair<int, double>(last_cell + cell, offset);
    }
    double search(int cell)
    {
		double length_pt =0;
 		
		for (size_t i = 0; i < region_.size(); i++)
        {
			region & r = region_[i];
            if (cell <= r.start_cell + r.count)
            {
				length_pt += (cell-r.start_cell)*r.length;
				break;
            }
			length_pt = r.start_pos + r.count * r.length;
        }

        if (false == region_.empty())
        {
			if (region_.back().start_cell + region_.back().count < cell)
			{
				int offset = cell-region_.back().start_cell-region_.back().count/*-1*/;
				if (offset < 0)
				{
					offset =0;
				}
				length_pt += offset * region_.back().length;
			}
		}

        return length_pt;
    }

    std::pair<int, double> search(int offset, double pos)
    {
		double skip_length =0;

		if (pos < 0)//cs102.ods
		{
			// A negative offset starts the shape in a cell before the given one: go back over the cells before it
			// until the offset is no longer negative, at most to the first cell. Cells after the last region have
			// the size of its cells (as in search(int)), cells without a size are passed over (without any
			// regions no cell has a size).
			const double rounding = 1e-6;
			int i = (int)region_.size() - 1;

			if (region_.empty())
				offset = 0;

			while (pos < -rounding && offset > 0 && i >= 0)
			{
				while (i > 0 && region_[i].start_cell >= offset)
					i--;

				const region & r = region_[i];
				const int cells = offset - r.start_cell;

				if (cells <= 0)
					break;

				if (!(r.length > 0))
				{
					offset -= cells;
				}
				else if (-pos >= cells * r.length)
				{
					pos += cells * r.length;
					offset -= cells;
				}
				else
				{
					// Clamp before the conversion: rounding can put the quotient above cells, which may be INT_MAX
					const double steps = std::ceil(-pos / r.length);
					const int step = steps >= cells ? cells : (steps < 1 ? 1 : (int)steps);

					pos += step * r.length;
					offset -= step;
				}
			}

			if (offset	< 0) offset	= 0;
			if (pos		< 0) pos	= 0;
		}
        
		for (size_t i = 0; i < region_.size(); i++)
        {
			region & r = region_[i];
			if (r.start_cell + r.count <= offset) 
			{
				skip_length = r.start_pos + r.count*r.length;
				continue;
			}
            if (pos + skip_length >= r.start_pos && pos + skip_length < (r.start_pos + r.count * r.length))
            {
				skip_length += (offset - r.start_cell) * r.length;
                const double diff = pos + skip_length - r.start_pos;
                
				int cell =  diff / r.length ;
                double offset_cell = diff - cell * r.length;
				if (offset_cell < 0)
				{
					offset_cell =0;
				}
                return std::pair<int, double>(r.start_cell + cell, offset_cell);
            }
        }

        if (region_.size() > 0)
        {
 			if (region_.back().start_cell + region_.back().count < offset)
			{
				skip_length += (offset - region_.back().start_cell - region_.back().count /*- 1*/) * region_.back().length;
			}
			
			region const & last_r	= region_[region_.size() - 1];
            const int last_cell	= last_r.start_cell + last_r.count;

			if (!(last_r.length > 0))
			{
				// The cells at the end have no size (hidden rows, rows of height 0): all of them are at the end of
				// the last cell with a size. Take the first of them that is not before the given one, at most the
				// last cell of the sheet.
				int cell = 0;
				for (size_t j = region_.size(); j > 0 && !(region_[j - 1].length > 0); j--)
					cell = region_[j - 1].start_cell;
				if (offset > cell)
					cell = offset;
				return std::pair<int, double>(cell < max_cell_ ? cell : max_cell_, 0);
			}

			const double last_pos	= last_r.start_pos + last_r.count * last_r.length;
            double diff = pos + skip_length - last_r.start_pos - (last_r.count * last_r.length);

            return search_tail(last_cell, diff, last_r.length);
        }
        else
            return std::pair<int, double>(offset, pos);
    }
    std::pair<int, double> search(double pos)
    {
        if (!(pos >= 0)) // also NaN
            pos = 0;
		for (size_t i = 0; i < region_.size(); i++)
        {
			region & r = region_[i];

            if (pos >= r.start_pos && pos < (r.start_pos + r.count * r.length))
            {
                const double diff	= pos - r.start_pos;
                const int	cell	=  diff / r.length;
                double		offset	= diff - cell * r.length;
				
				if (offset < 0)
				{
					offset =0;
				}
                return std::pair<int, double>(r.start_cell + cell, offset);
            }
        }

        if (region_.size() > 0)
        {
            region const & last_r = region_[region_.size() - 1];
            const int last_cell = last_r.start_cell + last_r.count;
            const double last_pos = last_r.start_pos + last_r.count * last_r.length;

            return search_tail(last_cell, pos - last_pos, last_r.length);
        }
        else
            return std::pair<int, double>(0, pos);
    }
private:
    // Cell and offset of a position diff past the end of the last region; last_cell is the first cell after it and
    // length its cell size. Without a size (hidden rows, rows of height 0) the position stays in last_cell. A position
    // past the last cell of the sheet ends at the far edge of that cell. Both are checked before the conversion to
    // int, which would overflow for a position far outside the sheet or a division by zero.
    std::pair<int, double> search_tail(int last_cell, double diff, double length) const
    {
        if (!(diff > 0)) // also NaN
            diff = 0;
        if (!(length > 0))
            return std::pair<int, double>(last_cell < max_cell_ ? last_cell : max_cell_, 0);

        const double cells = diff / length;
        if (!(cells < (double)max_cell_ - last_cell + 1))
            return std::pair<int, double>(max_cell_, length);

        const int cell = (int)cells;
        double offset = diff - cell * length;
        if (offset < 0)
            offset = 0;
        return std::pair<int, double>(last_cell + cell, offset);
    }

    int next_cell_;
    double next_pos_;
    double next_full_pos_;
    int max_cell_;
    std::vector<region> region_;
};

class xlsx_table_metrics::Impl
{
public:
    Impl() : cols_(16383), rows_(1048575)
    {}

    xlsx_table_position calc(double x_pt, double y_pt)
    {
        const std::pair<int, double> c = cols_.search (x_pt);
        const std::pair<int, double> r = rows_.search (y_pt);
      
		xlsx_table_position res = {(size_t)c.first, c.second, (size_t)r.first, r.second};
        return res;
    }

     xlsx_table_position calc(int offset_col, int offset_row, double x_pt, double y_pt)
    {
		std::pair<int, double> c ;
		std::pair<int, double> r ; 
		
		c = cols_.search(offset_col, x_pt);

		r = rows_.search(offset_row, y_pt);
        
		xlsx_table_position res = {(size_t)c.first, c.second, (size_t)r.first, r.second};
      
		return res;
    }
      xlsx_table_position calc(int last_col,int last_row)
    {
		std::pair<int, double> c = cols_.search (last_col, 0);
		std::pair<int, double> r = rows_.search (last_row, 0); 
		
     
		xlsx_table_position res = {(size_t)c.first, c.second, (size_t)r.first, r.second};
      
		return res;
    }
	  void update_pt(int offset_col,int offset_row,double &x_pt, double &y_pt)
    {	
		x_pt += cols_.search (offset_col);
		y_pt += rows_.search (offset_row);
     }

    xlsx_table_position calc_with_hidden(double x_pt, double y_pt)
    {
        const std::pair<int, double> c = cols_.search_full(x_pt);
        const std::pair<int, double> r = rows_.search_full(y_pt);

        xlsx_table_position res = {(size_t)c.first, c.second, (size_t)r.first, r.second};
        return res;
    }

    void update_pt_with_hidden(int offset_col, int offset_row, double &x_pt, double &y_pt)
    {
        x_pt += cols_.search_full(offset_col);
        y_pt += rows_.search_full(offset_row);
    }
	 
	 void add_cols(int count, double widht_pt)
    {
        return cols_.add(count, widht_pt);
    }

    void add_rows(int count, double height_pt, bool hidden)
    {
        return rows_.add(count, height_pt, hidden);
    }

private:
    regions cols_;
    regions rows_;    

};

xlsx_table_metrics::xlsx_table_metrics() : impl_(new xlsx_table_metrics::Impl() )
{
}

xlsx_table_metrics::~xlsx_table_metrics()
{
}

xlsx_table_position xlsx_table_metrics::calc(double x_pt, double y_pt)
{
    return impl_->calc (x_pt, y_pt);
}

xlsx_table_position xlsx_table_metrics::calc(int offset_col,int offset_row,double x_pt, double y_pt)
{
    return impl_->calc(offset_col, offset_row, x_pt, y_pt);
}
xlsx_table_position xlsx_table_metrics::calc(int last_col,int last_row)
{
    return impl_->calc (last_col, last_row);
}

void xlsx_table_metrics::update_pt(int offset_col,int offset_row,double &x_pt, double &y_pt)
{
    return impl_->update_pt (offset_col, offset_row, x_pt, y_pt);
}
xlsx_table_position xlsx_table_metrics::calc_with_hidden(double x_pt, double y_pt)
{
    return impl_->calc_with_hidden (x_pt, y_pt);
}
void xlsx_table_metrics::update_pt_with_hidden(int offset_col, int offset_row, double &x_pt, double &y_pt)
{
    return impl_->update_pt_with_hidden (offset_col, offset_row, x_pt, y_pt);
}
void xlsx_table_metrics::add_cols(int count, double width_pt)
{
    return impl_->add_cols (count, width_pt);
}

void xlsx_table_metrics::add_rows(int count, double height_pt, bool hidden)
{
    return impl_->add_rows (count, height_pt, hidden);
}

}
}
