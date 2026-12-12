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

#include "CFRecord.h"
#include <cstdint>
#include "CFStream.h"


namespace XLS
{

std::vector<char> CFRecord::intData(MAX_RECORD_SIZE);

char* CFRecord::staticDataAt(const size_t pos, const size_t size)
{
	const size_t needed = pos + size;
	if (intData.size() < needed)
	{
		size_t grown = intData.size() * 2;
		if (grown > MAX_RECORD_SIZE_XLSB)
			grown = MAX_RECORD_SIZE_XLSB;
		intData.resize(grown > needed ? grown : needed);
	}
	return intData.data() + pos;
}

// Create a record and read its data from the stream
CFRecord::CFRecord(CFStreamPtr stream, GlobalWorkbookInfoPtr global_info)
:	rdPtr(0), // seek to the start
	global_info_(global_info)
{
	file_ptr = static_cast<unsigned int>(stream->getStreamPointer());
	*stream >> type_id_;
	unsigned short size_short;
	*stream >> size_short;
	size_ = size_short;
	const auto maxRecordSize = 8224;
	if(size_ > maxRecordSize)
	{
		type_id_ = -1;
	}
	auto streamSize = stream->getStreamSize();
	if(stream->getStreamPointer() + size_ > streamSize)
	{
		size_ = streamSize - stream->getStreamPointer();
		type_id_ = -1;
	}
	data_ = new char[size_];
	
	unsigned long rec_data_pos = stream->getStreamPointer();

	stream->read(data_, size_);
	if((global_info) && (global_info->decryptor) && (0 != size_))
	{
		size_t block_size = global_info->Version == 0x0500 ? 16 : 1024;

		switch (type_id_) // this would decrease number of checks
		{
			case rt_BOF_BIFF8:
			case rt_BOF_BIFF4:
			case rt_BOF_BIFF3:
			case rt_BOF_BIFF2:
			case rt_FilePass:
			case rt_UsrExcl:
			case rt_FileLock:
			case rt_InterfaceHdr:
			case rt_RRDInfo:
			case rt_RRDHead:
				break;
			case rt_BoundSheet8:
			{
				if (global_info->Version == 0x0500)
					global_info->decryptor->Decrypt(data_/* + sizeof(unsigned int)*/, size_/* - sizeof(unsigned int)*/, rec_data_pos, block_size);
				else
					global_info->decryptor->Decrypt(data_ + sizeof(unsigned int), size_ - sizeof(unsigned int), rec_data_pos + sizeof(unsigned int), block_size);
			}break;
			default:
			{
				global_info->decryptor->Decrypt(data_, size_, rec_data_pos, block_size);
			}break;
		}
	}
}
// Create a record and read its data from the data stream
CFRecord::CFRecord(NSFile::CFileBinary &file, GlobalWorkbookInfoPtr global_info)
:	type_id_(rt_EOF),
	size_(0),
	data_(nullptr),
	rdPtr(0),
	global_info_(global_info)
{
	file_ptr = file.GetFilePosition();
	
	if (file.GetFilePosition() + 4 <= file.GetFileSize())
	{
		unsigned short size_short;
		DWORD size_read = 0;
		
		if (global_info->Version == 0x800)
		{
			BYTE type;
			file.ReadFile(&type, 1, size_read);
			type_id_ = type;

			if (type > 0x80)
			{
				file.ReadFile(&type, 1, size_read);
				type_id_ |= (type << 7);
			}
		}
		else
		{
			file.ReadFile((BYTE*)&type_id_, 2, size_read);
		}
		file.ReadFile((BYTE*)&size_short, 2, size_read);
		
		file_ptr += 4;
		
		if (file.GetFilePosition() + size_short < file.GetFileSize())
		{
			size_ = size_short;
			data_ = new char[size_];
			
			file.ReadFile((BYTE*)data_, size_, size_read);
		}
	}
}

CFRecord::CFRecord(NSBinPptxRW::CBinaryFileReader &reader, GlobalWorkbookInfoPtr global_info)
:	type_id_(rt_EOF),
    size_(0),
    data_(nullptr),
    rdPtr(0),
	global_info_(global_info)
{
    file_ptr = reinterpret_cast<std::uintptr_t>(reader.GetPointer(0)) ;
    BYTE length = 0;
    _UINT32 size = 0;
    if (reader.GetPos() + 2 < reader.GetSize())
    {
        type_id_= reader.XlsbReadRecordType();
        size = reader.XlsbReadRecordLength();

        std::bitset<16> typeIdBits(type_id_);
        std::bitset<32> sizeBits(size);

        if(typeIdBits[7] != 0)
            length += 2;
        else length += 1;

        if(sizeBits[23] == 1)
            length += 4;
        else if(sizeBits[15] == 1)
            length += 3;
        else if(sizeBits[7] == 1)
            length += 2;
        else
            length += 1;
    }

    file_ptr += length;
    sizeOfRecordTypeRecordLength = length;
       /* auto lambdaDetectBusyByteCount = [] (int val) -> {
            for (int i = 0; i < 4; ++i)
            {
                BYTE nPart = GetUChar();
                nValue |= (nPart & 0x7F) << (7 * i);
                if(0 == (nPart & 0x80))
                {
                    break;
                }
            }
        };*/
    if (reader.GetPos() + length + size_< reader.GetSize())
    {
        size_ = size;
        data_ = new char[size_];

        reader.GetArray(reinterpret_cast<BYTE*>(data_), size_);
    }
}

// Create an empty record
CFRecord::CFRecord(CFRecordType::TypeId type_id, GlobalWorkbookInfoPtr global_info)
:	file_ptr(-1),
	type_id_(type_id),
	size_(0),
	data_(nullptr),
	rdPtr(0),
	global_info_(global_info)
{
}

CFRecord::~CFRecord()
{
	if (data_)
	{
		delete[] data_;
	}
	data_ = nullptr;
}
bool CFRecord::isBOF()
{
	switch(type_id_)
	{
    case rt_BOF_BIFF8:
	case rt_BOF_BIFF4:
	case rt_BOF_BIFF3:
	case rt_BOF_BIFF2:
		return true;
	default:
        return false;
	}
    return false;
}
const CFRecordType::TypeId CFRecord::getTypeId() const
{
	return type_id_;
}
const CFRecordType::TypeString& CFRecord::getTypeString() const
{
	return CFRecordType::getStringById(type_id_);
}

// File Pointer to the start of the record in file
const unsigned int CFRecord::getStreamPointer() const
{
	if(-1 == file_ptr)
	{
		throw;// EXCEPT::LE::WrongAPIUsage("Stream pointer was not initialized", __FUNCTION__);
	}
	return file_ptr;
}


const char* CFRecord::getData() const
{
	if(data_)
	{
		return data_;
	}
	else
	{
		return intData.data();
	}
}


const size_t CFRecord::getDataSize() const
{
	return size_;
}

const BYTE CFRecord::getSizeOfRecordTypeRecordLength() const
{
    return sizeOfRecordTypeRecordLength;
}

const size_t CFRecord::getMaxRecordSize() const
{
	if(global_info_ && (global_info_.get()->Version == 0x0800))
	{
		return MAX_RECORD_SIZE_XLSB;
	}
	return MAX_RECORD_SIZE;
}


void CFRecord::appendRawData(CFRecordPtr where_from)
{
	appendRawData(where_from->getData(), where_from->getDataSize());
}


void CFRecord::appendRawData(const char* raw_data, const size_t size)
{
	char* data_new = new char[size_ + size];

	if (data_ && size_ > 0)
	{
		memcpy(data_new, data_, size_);
	}
	if (raw_data && size > 0)
	{
		memcpy(data_new + size_, raw_data, size);
	}
	size_ += size;
	std::swap(data_, data_new);

	if (data_new)
	{
		delete[] data_new;
		data_new = nullptr;
	}

}

void CFRecord::appendRawDataToStatic(const unsigned char *raw_data, const size_t size)
{
    if((MAX_RECORD_SIZE - rdPtr > size) ||
       (global_info_ && (global_info_.get()->Version == 0x0800) && (MAX_RECORD_SIZE_XLSB - rdPtr > size)))
    {
        memcpy(staticDataAt(rdPtr, size), raw_data, size);
        rdPtr += size;
    }

}
void CFRecord::appendRawDataToStatic(const wchar_t *raw_data, const size_t size)
{
    if(MAX_RECORD_SIZE - rdPtr > size)
    {
        for(int i = 0; i < size; ++i)
            storeAnyData(raw_data[i]);
    }
	else if(global_info_ && (global_info_.get()->Version == 0x0800) && (MAX_RECORD_SIZE_XLSB - rdPtr > size))
	{
		for(int i = 0; i < size; ++i)
		storeAnyData(raw_data[i]);
	}

}

bool CFRecord::loadAnyData(wchar_t & val)
{
    if (checkFitRead(2))
	{
	#if defined(_WIN32) || defined(_WIN64)
		 val = * getCurData<wchar_t>();
	#else
		unsigned short val_utf16 = * getCurData<unsigned short>();

		val = val_utf16;
	#endif
		rdPtr += 2;

		return true;
	}
	return false;
}

bool CFRecord::storeAnyData(const wchar_t & val)
{
    if (checkFitWrite(2))
    {
    #if defined(_WIN32) || defined(_WIN64)
        *reinterpret_cast<wchar_t*>(staticDataAt(rdPtr, sizeof(wchar_t))) = val;
        rdPtr += 2;
    #else
        unsigned short temp = val;
        storeAnyData(temp);
    #endif
        return true;
    }
    return false;
}

void CFRecord::insertDataFromRecordToBeginning(CFRecordPtr where_from)
{
	const char* src_data = where_from->getData();
	const size_t src_size = where_from->getDataSize();

	char* data_new = new char[size_ + src_size];
	memcpy(data_new, src_data, src_size);
	memcpy(data_new + src_size, data_, size_);
	size_ += src_size;
	std::swap(data_, data_new);
	delete[] data_new;
}


const size_t CFRecord::getRdPtr() const
{
	return rdPtr;
}


const bool CFRecord::isEOF() const
{
	return rdPtr >= size_;
}


// Checks whether the specified number of unsigned chars present in the non-read part of the buffer
// Doesn't generate an exception
const bool CFRecord::checkFitReadSafe(const size_t size) const
{
	if (rdPtr > size_)
		return false;
	return (rdPtr + size <= size_);
}

const bool CFRecord::checkFitWriteSafe(const size_t size) const
{
	if(global_info_ && (global_info_.get()->Version == 0x0800))
		return (rdPtr + size <= MAX_RECORD_SIZE_XLSB);
    return (rdPtr + size <= MAX_RECORD_SIZE);
}


// Checks whether the specified number of unsigned chars present in the non-read part of the buffer
// Generates an exception
bool CFRecord::checkFitRead(const size_t size) const
{
	return checkFitReadSafe(size) && rdPtr < MAX_RECORD_SIZE_XLSB;
}

bool CFRecord::checkFitWrite(const size_t size) const
{
	return checkFitWriteSafe(size);
}

void CFRecord::skipNunBytes(const size_t n)
{
	//ASSERT(data_); // This throws if we use skipNunBytes instead of reserveNunBytes
	if (size_ == 0 && data_ == nullptr)
	{
		if (checkFitWrite(n))
		{
			rdPtr += n;
		}
	}
	else if (checkFitRead(n))
	{
		rdPtr += n;
	}
}

void CFRecord::reserveNunBytes(const size_t n)
{
	if (rdPtr + n < MAX_RECORD_SIZE)
	{
		memset(staticDataAt(rdPtr, n), 0, n);
		rdPtr += n;
	}
	else if(global_info_ && (global_info_.get()->Version == 0x0800) && (rdPtr + n < MAX_RECORD_SIZE_XLSB))
	{
		memset(staticDataAt(rdPtr, n), 0, n);
		rdPtr += n;
	}

}


void CFRecord::RollRdPtrBack(const size_t n)
{
	//ASSERT(data_); // This throws if we use RollRdPtrBack while storing data
	if(rdPtr - n < 0)
	{
		throw;// EXCEPT::RT::WrongBiffRecord("Wrong record pointer rolling back size.", getTypeString());
	}
	rdPtr -= n;
}

void CFRecord::resetPointerToBegin()
{
	rdPtr = 0;
}

void CFRecord::save(NSBinPptxRW::CXlsbBinaryWriter& writer)
{
	writer.XlsbStartRecord(type_id_, rdPtr);
	writer.WriteBYTEArray((BYTE*)intData.data(), rdPtr);
}

void CFRecord::save(CFStreamPtr& writer)
{
	writer->write(&type_id_, 2);
	writer->write(&rdPtr, 2);
	writer->write(intData.data(), rdPtr);
}

CFRecord& CFRecord::operator >> (bool& val)
{
	(void)val;
	throw;// EXCEPT::LE::WrongAPIUsage("This function may only be called by mistake.", __FUNCTION__);
}

CFRecord& CFRecord::operator << (bool& val)
{
	(void)val;
	throw;// EXCEPT::LE::WrongAPIUsage("This function may only be called by mistake.", __FUNCTION__);
}


#if !defined(_WIN32) && !defined(_WIN64)
CFRecord& operator>>(CFRecord & record, std::string & str)
{
    str.clear();
    char symbol;
    do
    {
        if (!record.loadAnyData(symbol)) break;
        str += symbol;
    } while (symbol);
    return record;
}

CFRecord& operator>>(CFRecord & record, std::wstring & str)
{
    std::vector<unsigned short> utf16;
    str.clear();
    unsigned short symbol;
    do
    {
        if (!record.loadAnyData(symbol)) break;
        utf16.push_back(symbol);
    } while (symbol);

    str = convertUtf16ToWString(utf16.data(),utf16.size());
    utf16.clear();
    return record;
}
#endif
} // namespace XLS


