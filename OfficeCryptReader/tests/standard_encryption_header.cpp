/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The "standard" EncryptionInfo is a header, which ends with the name of the provider, and a verifier. Some files
// leave the name out, without even its terminating null, so only the header size tells where the verifier starts.

#include "../source/CryptTransform.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

// Defined in ECMACryptFile.cpp.
bool ReadStandartEncryptionInfo(unsigned char* data, int size, CRYPT::_ecmaCryptData& cryptData);

namespace
{
	void Append(std::vector<unsigned char>& data, uint32_t value)
	{
		for (int i = 0; i < 4; ++i)
			data.push_back(static_cast<unsigned char>(value >> (8 * i)));
	}

	std::vector<unsigned char> Info(size_t nameBytes, uint32_t saltSize)
	{
		std::vector<unsigned char> data;
		Append(data, static_cast<uint32_t>(32 + nameBytes)); // header size
		for (uint32_t value : { 0x24u, 0u, 0x660Eu, 0x8004u, 128u, 0x18u, 0u, 0u })
			Append(data, value);
		data.insert(data.end(), nameBytes, 0);
		Append(data, saltSize);
		data.insert(data.end(), 16, 'S'); // salt
		data.insert(data.end(), 16, 'V'); // encrypted verifier
		Append(data, 20);                 // hash size
		data.insert(data.end(), 32, 'H'); // encrypted verifier hash
		return data;
	}

	bool Read(std::vector<unsigned char> data, CRYPT::_ecmaCryptData& result)
	{
		return ReadStandartEncryptionInfo(data.data(), static_cast<int>(data.size()), result);
	}
}

TEST(StandardEncryptionHeader, FindsTheVerifierWithAndWithoutAName)
{
	for (size_t nameBytes : { 0, 2, 40 })
	{
		CRYPT::_ecmaCryptData result;
		ASSERT_TRUE(Read(Info(nameBytes, 16), result)) << nameBytes;
		EXPECT_EQ(std::string(16, 'S'), result.saltValue) << nameBytes;
		EXPECT_EQ(std::string(16, 'V'), result.encryptedVerifierInput) << nameBytes;
		EXPECT_EQ(std::string(32, 'H'), result.encryptedVerifierValue) << nameBytes;
	}
}

TEST(StandardEncryptionHeader, RefusesSizesThatDoNotFit)
{
	CRYPT::_ecmaCryptData result;
	EXPECT_FALSE(Read(Info(0, 0x100000), result)); // salt size

	std::vector<unsigned char> data = Info(0, 16);
	data[2] = 0x10; // header size
	EXPECT_FALSE(Read(data, result));

	data = Info(0, 16);
	data.resize(data.size() - 20); // cut inside the verifier hash
	EXPECT_FALSE(Read(data, result));
}
