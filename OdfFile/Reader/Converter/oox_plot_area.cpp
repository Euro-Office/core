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

#include "oox_plot_area.h"

#include <cmath>
#include <random>

#include <xml/simple_xml_writer.h>
#include <boost/algorithm/string.hpp>

#include "../Format/odfcontext.h"
#include "../Format/style_text_properties.h"
#include "../Format/style_chart_properties.h"

#include "oox_chart_shape.h"

#include "../../DataTypes/chartclass.h"

namespace cpdoccore {
	namespace oox {
		namespace
		{
			const double PI = 3.14159265358979323846;
			const double DEG2RAD = PI / 180.;

			int round_angle(double val, int min, int max)
			{
				if (!std::isfinite(val)) val = 0.;

				int result = (int)floor(val + 0.5);

				if (result < min) result = min;
				if (result > max) result = max;

				return result;
			}
			double length_vector(const double v[3])
			{
				return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
			}
			bool normalize_vector(double v[3])
			{
				double len = length_vector(v);

				if (len < 1e-10) return false;

				v[0] /= len; v[1] /= len; v[2] /= len;

				return true;
			}
			void cross_vector(const double a[3], const double b[3], double res[3])
			{
				res[0] = a[1] * b[2] - a[2] * b[1];
				res[1] = a[2] * b[0] - a[0] * b[2];
				res[2] = a[0] * b[1] - a[1] * b[0];
			}
			bool get_vector(odf_reader::chart_format_properties_ptr & properties, const std::wstring & name, double res[3], bool normalize = true)
			{
				_CP_OPT(double) x, y, z;

				odf_reader::GetProperty(properties, name + L"-x", x);
				odf_reader::GetProperty(properties, name + L"-y", y);
				odf_reader::GetProperty(properties, name + L"-z", z);

				if (!x || !y || !z) return false;

				double v[3] = { *x, *y, *z };

				if (normalize && !normalize_vector(v)) return false; //keep the default of the caller

				res[0] = v[0]; res[1] = v[1]; res[2] = v[2];

				return true;
			}
			//perspective [0..100] to camera distance (length dr3d:vrp)[7500..200000]
			int camera_distance_to_perspective(double distance)
			{
				const double min_distance = 7500., max_distance = 200000.;

				if (std::isnan(distance)) distance = max_distance;
				if (distance < min_distance) distance = min_distance;
				if (distance > max_distance) distance = max_distance;

				double a = 100. * max_distance * min_distance / (max_distance - min_distance);
				double b = -a / max_distance;

				//as LibreOffice: the perspective is rounded to an integer, then doubled
				return 2 * (int)floor(a / distance + b + 0.5);
			}
			bool is_zero_vector(odf_reader::chart_format_properties_ptr & properties, const std::wstring & name)
			{
				_CP_OPT(double) x, y, z;

				odf_reader::GetProperty(properties, name + L"-x", x);
				odf_reader::GetProperty(properties, name + L"-y", y);
				odf_reader::GetProperty(properties, name + L"-z", z);

				return x && y && z && *x == 0. && *y == 0. && *z == 0.;
			}
			double dot_vector(const double a[3], const double b[3])
			{
				return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
			}
			//the rotation of m as angles about X, Y and Z, applied in this order (m = Rz * Ry * Rx), the way
			//basegfx::B3DHomMatrix::decompose splits it: scale and shear are taken out of the columns first.
			//false (and the angles 0) when m holds no rotation (non-finite values, a column of length 0)
			bool rotation_angles(const double m[3][3], double rot[3][3], double & x, double & y, double & z)
			{
				x = y = z = 0.;

				double c[3][3]; //c[j] = column j

				for (int j = 0; j < 3; j++)
				{
					for (int i = 0; i < 3; i++)
					{
						if (!std::isfinite(m[i][j])) return false;
						c[j][i] = m[i][j];
					}
				}
				if (!normalize_vector(c[0])) return false;

				double d = dot_vector(c[0], c[1]);
				for (int i = 0; i < 3; i++) c[1][i] -= d * c[0][i];
				if (!normalize_vector(c[1])) return false;

				d = dot_vector(c[0], c[2]);
				for (int i = 0; i < 3; i++) c[2][i] -= d * c[0][i];
				d = dot_vector(c[1], c[2]);
				for (int i = 0; i < 3; i++) c[2][i] -= d * c[1][i];
				if (!normalize_vector(c[2])) return false;

				double n[3];
				cross_vector(c[1], c[2], n);

				if (dot_vector(c[0], n) < 0) //mirrored
				{
					for (int j = 0; j < 3; j++)
						for (int i = 0; i < 3; i++) c[j][i] = -c[j][i];
				}
				for (int j = 0; j < 3; j++)
					for (int i = 0; i < 3; i++) rot[i][j] = c[j][i];

				if (c[0][2] >= 1. - 1e-9)
				{
					y = -PI / 2.;
					x = atan2(-c[1][0], c[1][1]);
				}
				else if (c[0][2] <= -1. + 1e-9)
				{
					y = PI / 2.;
					x = atan2(c[1][0], c[1][1]);
				}
				else
				{
					y = asin(-c[0][2]);
					x = atan2(c[1][2], c[2][2]);
					z = atan2(c[0][1], c[0][0]);
				}
				return true;
			}
			double shift_angle(double val) //to ]-pi, pi]
			{
				while (val <= -PI) val += 2. * PI;
				while (val > PI) val -= 2. * PI;
				return val;
			}
			int round_degrees(double rad) //to ]-180, 180]
			{
				int result = round_angle(rad / DEG2RAD, -360, 360);

				while (result <= -180) result += 360;
				while (result > 180) result -= 360;

				return result;
			}
		}
		oox_plot_area::oox_plot_area() : no_used_local_tables_(false)
		{
			std::random_device rd;
			std::mt19937 gen(rd());
			std::uniform_int_distribution<> distrib(1001, 9999);

			axis_id_ += distrib(gen);
		}

		void oox_plot_area::add_chart(int type)
		{
			oox_chart_ptr chart;
			switch (type)
			{
			case odf_types::chart_class::line:
				chart = oox_line_chart::create();
				break;
			case odf_types::chart_class::area:
				chart = oox_area_chart::create();
				break;
			case odf_types::chart_class::circle:
				chart = oox_pie_chart::create();
				break;
			case odf_types::chart_class::ring:
				chart = oox_doughnut_chart::create();
				break;
			case odf_types::chart_class::scatter:
				chart = oox_scatter_chart::create();
				break;
			case odf_types::chart_class::radar:
				chart = oox_radar_chart::create();
				break;
			case odf_types::chart_class::bar:
				chart = oox_bar_chart::create();
				break;
			case odf_types::chart_class::stock:
				chart = oox_stock_chart::create();
				break;
			case odf_types::chart_class::bubble:
				chart = oox_bubble_chart::create();
				break;
			case odf_types::chart_class::surface:
				chart = oox_area_chart::create();
				break;
			case odf_types::chart_class::filled_radar:
				chart = oox_radar_chart::create(L"filled");
				break;
			case odf_types::chart_class::gantt:
			default:
				chart = oox_bar_chart::create();
				break;
			}
			charts_.push_back(chart);
		}

		void oox_plot_area::add_axis(odf_reader::chart::axis& content)
		{
			unsigned int id = content.type_ != 0 ? axis_id_++ : 0;
			oox_axis_content_ptr ax = oox_axis_content::create(id);
			ax->content_ = content;

			if (content.dimension_ == L"x") axis_.insert(axis_.begin(), ax);
			else axis_.push_back(ax);
		}
		void oox_plot_area::set_no_local_table(bool val)
		{
			no_used_local_tables_ = val;
		}
		void oox_plot_area::set_data_table(odf_reader::chart::simple& content)
		{
			data_table_content_ = content;
		}
		void oox_plot_area::reset_cross_axis()//required after all additions
		{
			for (size_t i = 0; i < axis_.size(); i++)
			{
				for (size_t j = 0; j < charts_.size(); j++)
				{
					charts_[j]->add_axis(axis_[i]->get_Id());
				}
			}

			for (size_t i = 0; i < axis_.size(); i++)
			{
				int curr_id = axis_[i]->get_Id();

				if (curr_id < 1) continue;

				for (size_t j = 0; j < axis_.size(); j++)
				{
					if (axis_[j]->get_Id() == curr_id)continue;

					axis_[j]->add_CrossedId(curr_id);
				}
			}
		}
		void oox_plot_area::oox_serialize_view3D(std::wostream& _Wostream)
		{
			_CP_OPT(std::wstring)	strVal;
			_CP_OPT(bool)			perspective;
			_CP_OPT(bool)			right_angled_axes;

			odf_reader::GetProperty(properties_, L"transform", strVal);
			odf_reader::GetProperty(properties_, L"perspective", perspective);
			odf_reader::GetProperty(properties_, L"right-angled-axes", right_angled_axes);

			if (!strVal) return;

			size_t pos_matrix = strVal->find(L"matrix");

			if (pos_matrix == std::wstring::npos) return;

			size_t pos_bracket = strVal->find(L"(", pos_matrix + 6);
			if (pos_bracket == std::wstring::npos) return;

			size_t pos_bracket_end = strVal->find(L")", pos_bracket);
			if (pos_bracket_end == std::wstring::npos) return;

			std::wstring tmp = strVal->substr(pos_bracket + 1, pos_bracket_end - pos_bracket - 1);

			boost::algorithm::trim(tmp);

			std::vector<std::wstring> values;

			boost::algorithm::split(values, tmp, boost::algorithm::is_any_of(L" \t,"), boost::algorithm::token_compress_on);

			if (values.size() < 12) return;

			//dr3d:transform="matrix(a b c d e f g h i j k l)" is column major - the first
			//triple is the first column of the matrix (the image of the X axis), the last
			//triple is the translation
			double m[3][3];

			for (int col = 0; col < 3; col++)
			{
				for (int row = 0; row < 3; row++)
				{
					m[row][col] = XmlUtils::GetDouble(values[col * 3 + row]);
				}
			}

			//camera
			double vpn[3] = { 0., 0., 1. };
			double vup[3] = { 0., 1., 0. };

			get_vector(properties_, L"vpn", vpn);
			get_vector(properties_, L"vup", vup);

			double view[3][3] = { { 1., 0., 0. }, { 0., 1., 0. }, { 0., 0., 1. } };
			double right[3];

			cross_vector(vup, vpn, right);

			if (normalize_vector(right))
			{
				view[0][0] = right[0]; view[0][1] = right[1]; view[0][2] = right[2];

				cross_vector(vpn, right, view[1]);

				view[2][0] = vpn[0]; view[2][1] = vpn[1]; view[2][2] = vpn[2];
			}

			double r[3][3];

			for (int row = 0; row < 3; row++)
			{
				for (int col = 0; col < 3; col++)
				{
					r[row][col] = view[row][0] * m[0][col] + view[row][1] * m[1][col] + view[row][2] * m[2][col];
				}
			}

			//a doughnut turns like a pie, as in LibreOffice's OOXML import
			bool bPie = this->current_chart_->type_ == CHART_TYPE_PIE || this->current_chart_->type_ == CHART_TYPE_DOUGHNUT;

			bool bRightAngledAxes = right_angled_axes.get_value_or(false);

			double rot[3][3] = { { 1., 0., 0. }, { 0., 1., 0. }, { 0., 0., 1. } };
			double angle_x, angle_y, angle_z;

			rotation_angles(r, rot, angle_x, angle_y, angle_z);

			angle_x = shift_angle(angle_x);
			angle_y = shift_angle(angle_y);
			angle_z = shift_angle(angle_z);

			if (angle_z < -PI / 2. || angle_z > PI / 2.) //the same rotation, with the angle about Z in [-90, 90]
			{
				angle_x = shift_angle(angle_x - PI);
				angle_y = shift_angle(PI - angle_y);
				angle_z = shift_angle(angle_z - PI);
			}

			//dr3d:vpn and dr3d:vup of (0 0 0) are only written by our own ODF writer before it followed
			//LibreOffice: its matrix holds rotX and rotY directly as the angles about X and Y, never an angle
			//about Z. LibreOffice keeps such a camera when it changes the view, but then writes its own matrix
			//form, which has an angle about Z unless the rotation is 0
			bool bOwnOldFile = is_zero_vector(properties_, L"vpn") && is_zero_vector(properties_, L"vup")
				&& std::abs(sin(angle_z)) <= 1e-7;

			//as LibreOffice (Diagram::getRotation): with right-angled axes the angles about X and Y are the
			//view; otherwise the matrix is elevation (about X) times rotation (about Y)
			double elevation, rotation;

			if ((bRightAngledAxes && !bPie) || bOwnOldFile)
			{
				elevation	= angle_x;
				rotation	= angle_y;
			}
			else if (std::abs(sin(angle_z)) <= 1e-7)
			{
				elevation	= cos(angle_y) < 0 ? -angle_x : angle_x;
				rotation	= angle_y;
			}
			else
			{
				//as ThreeDHelper::convertXYZAngleRadToElevationRotationDeg: the elevation from the element
				//(2, 3) of the matrix, which also holds for a matrix with an angle about Z
				rotation	= atan2(rot[0][2], rot[0][0]);
				elevation	= std::abs(cos(rotation)) > 1e-7 ? atan2(-rot[1][2] / cos(rotation), rot[1][1])
														 : atan2(rot[2][1], rot[1][1]);
			}

			int nRotX = round_degrees(elevation);
			int nRotY = round_degrees(-rotation);

			if (bPie && bOwnOldFile)
			{
				nRotX -= 90; //the old writer added 90
			}
			else if (bPie)
			{
				//LibreOffice: elevation [-90, 0] = rotX [0, 90]; the turn of a pie is chart:angle-offset.
				//Elevation 0 is rotX 90 here (seen from the top), as LibreOffice's OOXML import maps it back;
				//LibreOffice's export writes rotX 0 for it (seen from the side)
				if (nRotX <= 0) nRotX += 90;

				_CP_OPT(int) angle_offset;
				odf_reader::GetProperty(properties_, L"angle-offset", angle_offset);

				nRotY = 450 - angle_offset.get_value_or(90);
			}
			nRotY %= 360;
			if (nRotY < 0) nRotY += 360;

			if (bPie)
			{
				if (nRotX < 0) nRotX = 0;
				if (nRotX > 90) nRotX = 90;
			}
			else
			{
				if (nRotX < -90) nRotX = -90;
				if (nRotX > 90) nRotX = 90;
			}

			int nPerspective = 0; //parallel projection

			if (!perspective || *perspective)
			{
				double vrp[3];

				//the old writer always wrote the same dr3d:vrp and kept no perspective: the OOXML default
				if (bOwnOldFile)
					nPerspective = 30;
				else
					nPerspective = get_vector(properties_, L"vrp", vrp, false) ? camera_distance_to_perspective(length_vector(vrp)) : 30;
			}
			CP_XML_WRITER(_Wostream)
			{
				CP_XML_NODE(L"c:view3D")
				{
					CP_XML_NODE(L"c:rotX")
					{
						CP_XML_ATTR(L"val", nRotX);
					}
					CP_XML_NODE(L"c:rotY")
					{
						CP_XML_ATTR(L"val", nRotY);
					}
					CP_XML_NODE(L"c:depthPercent")
					{
						CP_XML_ATTR(L"val", 100);
					}
					CP_XML_NODE(L"c:rAngAx")
					{
						CP_XML_ATTR(L"val", bRightAngledAxes ? 1 : 0);
					}
					if (false == bRightAngledAxes)
					{
						CP_XML_NODE(L"c:perspective")
						{
							CP_XML_ATTR(L"val", nPerspective);
						}
					}
				}
			}
		}
		void oox_plot_area::oox_serialize(std::wostream & _Wostream)
		{
			reset_cross_axis();

			oox_chart_shape shape;
			shape.set(graphic_properties_, fill_);

			CP_XML_WRITER(_Wostream)
			{
				CP_XML_NODE(L"c:plotArea")
				{
					//CP_XML_NODE(L"c:layout"){}
					bool axisPresent = true;

					for (size_t i = 0; i < charts_.size(); i++)
					{
						charts_[i]->oox_serialize(CP_XML_STREAM());

						if (charts_[i]->type_ == CHART_TYPE_PIE ||
							charts_[i]->type_ == CHART_TYPE_DOUGHNUT) axisPresent = false;
					}
					if (axisPresent)
					{
						for (size_t i = 0; i < axis_.size(); i++)
						{
							axis_[i]->oox_serialize(CP_XML_STREAM());
						}
					}
					if (data_table_content_.bEnabled)
					{
						_CP_OPT(bool) boolVal;

						CP_XML_NODE(L"c:dTable")
						{
							odf_reader::GetProperty(data_table_content_.properties_, L"show-horizontal-border", boolVal);
							if (boolVal)
							{
								CP_XML_NODE(L"c:showHorzBorder")
								{
									CP_XML_ATTR(L"val", *boolVal);
								}
							}
							odf_reader::GetProperty(data_table_content_.properties_, L"show-vertical-border", boolVal);
							if (boolVal)
							{
								CP_XML_NODE(L"c:showVertBorder")
								{
									CP_XML_ATTR(L"val", *boolVal);
								}
							}
							odf_reader::GetProperty(data_table_content_.properties_, L"show-outline", boolVal);
							if (boolVal)
							{
								CP_XML_NODE(L"c:showOutline")
								{
									CP_XML_ATTR(L"val", *boolVal);
								}
							}
							odf_reader::GetProperty(data_table_content_.properties_, L"show-keys", boolVal);
							if (boolVal)
							{
								CP_XML_NODE(L"c:showKeys")
								{
									CP_XML_ATTR(L"val", *boolVal);
								}
							}
							
							oox_chart_shape shape_table;
							shape_table.set(data_table_content_.graphic_properties_, data_table_content_.fill_);
							shape_table.oox_serialize(CP_XML_STREAM());
							
							if (data_table_content_.text_properties_)
							{
								CP_XML_NODE(L"c:txPr")
								{
									CP_XML_NODE(L"a:bodyPr") {}
									CP_XML_NODE(L"a:lstStyle") {}

									CP_XML_NODE(L"a:p")
									{
										CP_XML_NODE(L"a:pPr")
										{
											CP_XML_NODE(L"a:defRPr")
											{
												//odf_reader::fonts_container & fonts = context.fontContainer();
												odf_reader::fonts_container fonts;
												data_table_content_.text_properties_->oox_serialize(CP_XML_STREAM(), true, fonts);
											}
										}
									}
								}
							}
						}
					}
					shape.oox_serialize(CP_XML_STREAM());
				}
			}
		}
	}
}
