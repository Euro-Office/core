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
#include "EncryptionHeader.h"

#undef GETBIT
#define GETBIT(from, num) (((from) & (1 << (num))) != 0)

namespace DocFileFormat
{
	EncryptionHeader::EncryptionHeader( FileInformationBlock* fib, POLE::Stream* tableStream ) : bStandard(false), bXOR(false), bAES(false)
	{
		VirtualStreamReader tStream( tableStream, 0, fib->m_nWordVersion);

		if (fib->m_FibBase.fObfuscation || fib->m_nWordVersion > 0)
		{
			bXOR = true;
			
			crypt_data_xor.key  = fib->m_FibBase.lKey >> 16;
			crypt_data_xor.hash  = fib->m_FibBase.lKey - (crypt_data_xor.key << 16);
		}
		else
		{
			unsigned short vMajor = tStream.ReadUInt16();
			unsigned short vMinor = tStream.ReadUInt16();
			(void)vMinor;

			if(0x0001 == vMajor) // RC4 encryption header structure
			{// fib->m_FibBase.lKey == 52 
				bStandard = true;

				crypt_data_rc4.Salt.b1  = tStream.ReadUInt32();
				crypt_data_rc4.Salt.b2  = tStream.ReadUInt32();
				crypt_data_rc4.Salt.b3  = tStream.ReadUInt32();
				crypt_data_rc4.Salt.b4  = tStream.ReadUInt32();
				
				crypt_data_rc4.EncryptedVerifier.b1  = tStream.ReadUInt32();
				crypt_data_rc4.EncryptedVerifier.b2  = tStream.ReadUInt32();
				crypt_data_rc4.EncryptedVerifier.b3  = tStream.ReadUInt32();
				crypt_data_rc4.EncryptedVerifier.b4  = tStream.ReadUInt32();
				
				crypt_data_rc4.EncryptedVerifierHash.b1  = tStream.ReadUInt32();
				crypt_data_rc4.EncryptedVerifierHash.b2  = tStream.ReadUInt32();
				crypt_data_rc4.EncryptedVerifierHash.b3  = tStream.ReadUInt32();
				crypt_data_rc4.EncryptedVerifierHash.b4  = tStream.ReadUInt32();
			}
			else
			{
				bAES					= true;
				crypt_data_aes.bAgile	= false;

				unsigned short flags = tStream.ReadUInt32();
				unsigned char *pDataRead = nullptr;

				// TODO: these bit positions are off by one. MS-OFFCRYPTO EncryptionHeaderFlags puts fCryptoAPI
				// at bit 2, fDocProps at 3, fExternal at 4 and fAES at 5 (EncryptionHeaderFlags::load in XlsFile
				// reads them correctly). So fDocProps here really holds fCryptoAPI, which is always 1 for RC4
				// CryptoAPI. XlsFile's RC4EncryptionHeader has the same off-by-one.
				// Before fixing, also rework the SummaryInformation handling in WordDocument::DecryptStream: the
				// specs disagree on what fDocProps means. MS-OFFCRYPTO says 1 = properties NOT encrypted. MS-DOC
				// 2.2.6.3 says 1 = properties moved to an "Encryption" stream, SummaryInformation absent and
				// DocumentSummaryInformation a placeholder. Nothing reads that stream yet. Test with encrypted
				// .doc files.
				bool fCryptoAPI				= GETBIT(flags, 1);
				(void)fCryptoAPI;
				crypt_data_aes.fDocProps	= GETBIT(flags, 2);
				bool fExternal				= GETBIT(flags, 3);
				(void)fExternal;
				bool fAES					= GETBIT(flags, 4);
				(void)fAES;

			//EncryptionHeader
				int HeaderSize	= tStream.ReadUInt32();
				(void)HeaderSize;
				int Flags		= tStream.ReadUInt32();
				(void)Flags;
				int SizeExtra	= tStream.ReadUInt32();
				(void)SizeExtra;
				int AlgID		= tStream.ReadUInt32();
				int AlgIDHash	= tStream.ReadUInt32();
				int KeySize		= tStream.ReadUInt32();
				int ProviderType= tStream.ReadUInt32();
				int Reserved1	= tStream.ReadUInt32();
				(void)Reserved1;
				int Reserved2	= tStream.ReadUInt32();
				(void)Reserved2;

				int pos		= tStream.GetPosition();
				int size	= tStream.GetSize();

				std::vector<char> dataCSPName;
				while(pos  < size - 1)
				{
					dataCSPName.push_back(tStream.ReadByte());
					dataCSPName.push_back(tStream.ReadByte());
					if (dataCSPName[dataCSPName.size() - 1] == 0 && dataCSPName[dataCSPName.size() - 2] == 0)
					{
						break;
					}
					pos+=2;//unicode null-terminate string
				}
			//EncryptionVerifier
				crypt_data_aes.saltSize = tStream.ReadUInt32();
				pDataRead = tStream.ReadBytes(crypt_data_aes.saltSize, true);
				if (pDataRead)
				{
					crypt_data_aes.saltValue = std::string((char*)pDataRead, crypt_data_aes.saltSize);	
					delete pDataRead;
				}
				
				pDataRead = tStream.ReadBytes(0x10, true);
				if (pDataRead)
				{
					crypt_data_aes.encryptedVerifierInput = std::string((char*)pDataRead, 0x10);
					delete pDataRead;
				}

				crypt_data_aes.hashSize = tStream.ReadUInt32();
						
				int szEncryptedVerifierHash = (ProviderType == 0x0001) ? 0x14 : 0x20;
				pDataRead = tStream.ReadBytes(szEncryptedVerifierHash, true);
				if (pDataRead)
				{
					crypt_data_aes.encryptedVerifierValue = std::string((char*)pDataRead, szEncryptedVerifierHash);
					delete pDataRead;
				}

				//------------------------------------------------------------------------------------------
				switch(AlgIDHash)
				{
					case 0x8003: crypt_data_aes.hashAlgorithm = CRYPT_METHOD::MD5;	break;
					case 0x0000: 
					case 0x8004: crypt_data_aes.hashAlgorithm = CRYPT_METHOD::SHA1;	break;
					default: break;
				}
				crypt_data_aes.spinCount = 0;

				switch(AlgID)
				{
				case 0x0000: // "determined by flags": binary .doc files only use RC4 (CryptoAPI), never AES
				case 0x6801:
					crypt_data_aes.cipherAlgorithm = CRYPT_METHOD::RC4;		
					crypt_data_aes.keySize = KeySize / 8;
					
					if (crypt_data_aes.keySize == 0)	{ crypt_data_aes.keySize = 5; } // 40 bit
					break;
				case 0x660E:	
					crypt_data_aes.cipherAlgorithm = CRYPT_METHOD::AES_ECB;
					crypt_data_aes.keySize	= 128 /8;	
					break;
				case 0x660F:	
					crypt_data_aes.cipherAlgorithm = CRYPT_METHOD::AES_ECB;
					crypt_data_aes.keySize	= 192 /8;	
					break;
				case 0x6610:	
					crypt_data_aes.cipherAlgorithm = CRYPT_METHOD::AES_ECB;
					crypt_data_aes.keySize	= 256 /8;	
					break;
				default: break;
				}

				//switch(ProviderType)
				//{
				//	case 0x0001:	crypt_data_aes.cipherAlgorithm = CRYPT_METHOD::RC4;		break;
				//	case 0x0018:	crypt_data_aes.cipherAlgorithm = CRYPT_METHOD::AES_ECB; break;
				//}
			}
		}
	}
}
