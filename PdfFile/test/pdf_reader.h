/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#pragma once

#include <map>
#include <string>
#include <vector>

// A small PDF reader for tests that check what CPdfFile's writer put in a file,
// object by object, without going through the library's own reader.
//
// It reads files the way CPdfFile writes them: one "N 0 obj ... endobj" after
// another in plain text, with only stream data compressed (FlateDecode). Object
// streams and incremental updates are not supported.
namespace PdfTest
{
	// A PDF object
	struct CPdfValue
	{
		enum EType { Null, Number, Name, Ref, Array, Dict, String, Keyword };
		EType eType = Null;
		double dNumber = 0;
		int nRef = 0;      // the object number of a Ref
		std::string sText; // a name with its '/', a string with its delimiters, or a keyword
		std::vector<CPdfValue> arrItems;        // the items of an Array
		std::map<std::string, CPdfValue> mDict; // the entries of a Dict, keys with their '/'

		// The entry of a dictionary, Null if there is none
		const CPdfValue& operator[](const std::string& sKey) const;
		// The numbers in an array
		std::vector<double> Numbers() const;
	};

	// The objects of a PDF file
	class CPdfObjects
	{
	public:
		explicit CPdfObjects(const std::string& sPdf);

		// Null if there is no such object
		const CPdfValue& Object(int nObj) const;
		// The object a Ref points to; any other value as it is
		const CPdfValue& Resolve(const CPdfValue& oValue) const;
		// The data of the stream a Ref points to, inflated when it is FlateDecode
		std::string Stream(const CPdfValue& oRef) const;
		// The first /Type /Page object, Null if there is none
		const CPdfValue& Page() const;
		// The content of that page: its content streams, in order
		std::string PageContent() const;
		// How many objects have sName as the value of sKey, e.g. ("/Type", "/Mask")
		size_t Count(const std::string& sKey, const std::string& sName) const;

	private:
		std::map<int, CPdfValue> m_mObjects;
		std::map<int, std::string> m_mStreams;
	};

	// An operator of a content stream with the operand tokens before it. The
	// brackets of an array operand are tokens of their own.
	struct CPdfOperation
	{
		std::string sOperator;
		std::vector<std::string> arrOperands;
	};

	// Splits a content stream into operations
	std::vector<CPdfOperation> ParseContent(const std::string& sContent);
}
