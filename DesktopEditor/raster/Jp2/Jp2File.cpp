/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "Jp2File.h"
#include "../../common/File.h"

#include "openjpeg.h"

#include <algorithm>
#include <cstring>

namespace NSJp2
{
	namespace
	{
		// Same limit as CxImage (CXIMAGE_MAX_MEMORY), here for OpenJPEG's decoded
		// samples: up to 4 components of 32 bits per pixel, so 64 megapixels
		const unsigned long long c_nMaxDecodedBytes = 1073741824;
		const unsigned long long c_nMaxDecodedBytesPerPixel = 16;

		// Gray, gray and alpha, RGB, RGBA or CMYK. Further components are not decoded
		const OPJ_UINT32 c_nMaxComponents = 4;

		struct CMemoryStream
		{
			const BYTE* pData;
			OPJ_SIZE_T nSize;
			OPJ_SIZE_T nPos;
		};

		OPJ_SIZE_T Read(void* pBuffer, OPJ_SIZE_T nBytes, void* pUserData)
		{
			CMemoryStream* pStream = (CMemoryStream*)pUserData;
			const OPJ_SIZE_T nLeft = pStream->nSize - pStream->nPos;
			if (0 == nLeft)
				return (OPJ_SIZE_T)-1;

			nBytes = std::min(nBytes, nLeft);
			memcpy(pBuffer, pStream->pData + pStream->nPos, nBytes);
			pStream->nPos += nBytes;
			return nBytes;
		}

		OPJ_OFF_T Skip(OPJ_OFF_T nBytes, void* pUserData)
		{
			CMemoryStream* pStream = (CMemoryStream*)pUserData;
			if (nBytes < 0 || (OPJ_UINT64)nBytes > pStream->nSize - pStream->nPos)
				return -1;

			pStream->nPos += (OPJ_SIZE_T)nBytes;
			return nBytes;
		}

		OPJ_BOOL Seek(OPJ_OFF_T nOffset, void* pUserData)
		{
			CMemoryStream* pStream = (CMemoryStream*)pUserData;
			if (nOffset < 0 || (OPJ_UINT64)nOffset > pStream->nSize)
				return OPJ_FALSE;

			pStream->nPos = (OPJ_SIZE_T)nOffset;
			return OPJ_TRUE;
		}

		void Quiet(const char*, void*) {}

		bool IsJp2(const BYTE* pBuffer, size_t nSize)
		{
			static const BYTE c_arSignature[12] = {0x00, 0x00, 0x00, 0x0C, 'j', 'P', ' ', ' ', 0x0D, 0x0A, 0x87, 0x0A};
			return nSize >= sizeof(c_arSignature) && 0 == memcmp(pBuffer, c_arSignature, sizeof(c_arSignature));
		}

		bool IsSizeAllowed(OPJ_UINT64 nWidth, OPJ_UINT64 nHeight)
		{
			return nWidth > 0 && nHeight > 0 && nWidth <= c_nMaxDecodedBytes / c_nMaxDecodedBytesPerPixel / nHeight;
		}

		bool LimitComponents(opj_codec_t* pCodec, const opj_image_t* pImage)
		{
			if (pImage->numcomps <= c_nMaxComponents)
				return true;

			const OPJ_UINT32 arComponents[c_nMaxComponents] = {0, 1, 2, 3};
			return opj_set_decoded_components(pCodec, c_nMaxComponents, arComponents, OPJ_FALSE);
		}

		opj_image_t* DecodeImage(const BYTE* pBuffer, size_t nSize)
		{
			CMemoryStream oSource = {pBuffer, nSize, 0};
			opj_stream_t* pStream = opj_stream_default_create(OPJ_TRUE);
			opj_codec_t* pCodec = opj_create_decompress(IsJp2(pBuffer, nSize) ? OPJ_CODEC_JP2 : OPJ_CODEC_J2K);
			opj_image_t* pImage = NULL;

			bool bResult = false;
			if (pStream && pCodec)
			{
				opj_stream_set_user_data(pStream, &oSource, NULL);
				opj_stream_set_user_data_length(pStream, nSize);
				opj_stream_set_read_function(pStream, Read);
				opj_stream_set_skip_function(pStream, Skip);
				opj_stream_set_seek_function(pStream, Seek);

				opj_set_info_handler(pCodec, Quiet, NULL);
				opj_set_warning_handler(pCodec, Quiet, NULL);
				opj_set_error_handler(pCodec, Quiet, NULL);

				opj_dparameters_t oParameters;
				opj_set_default_decoder_parameters(&oParameters);

				// The size is checked before opj_decode allocates the components
				bResult = opj_setup_decoder(pCodec, &oParameters)
						  && opj_read_header(pStream, pCodec, &pImage)
						  && IsSizeAllowed(pImage->x1 - pImage->x0, pImage->y1 - pImage->y0)
						  && LimitComponents(pCodec, pImage)
						  && opj_decode(pCodec, pStream, pImage)
						  && opj_end_decompress(pCodec, pStream);
			}

			opj_stream_destroy(pStream);
			opj_destroy_codec(pCodec);
			if (!bResult)
			{
				opj_image_destroy(pImage);
				return NULL;
			}
			return pImage;
		}

		BYTE To8Bit(OPJ_INT32 nValue, const opj_image_comp_t& oComponent)
		{
			long long nSample = nValue;
			if (oComponent.sgnd)
				nSample += 1LL << (oComponent.prec - 1);

			const long long nMax = (1LL << oComponent.prec) - 1;
			nSample = std::max(0LL, std::min(nSample, nMax));
			return (BYTE)(oComponent.prec >= 8 ? nSample >> (oComponent.prec - 8) : nSample * 255 / nMax);
		}

		BYTE ClampToByte(float fValue)
		{
			return fValue <= 0.0f ? 0 : (fValue >= 255.0f ? 255 : (BYTE)(fValue + 0.5f));
		}

		// Position in a subsampled component of the same image area
		OPJ_UINT32 Scale(OPJ_UINT32 nPos, OPJ_UINT32 nComponentSize, OPJ_UINT32 nImageSize)
		{
			return nComponentSize == nImageSize ? nPos : (OPJ_UINT32)((OPJ_UINT64)nPos * nComponentSize / nImageSize);
		}

		bool ImageToFrame(const opj_image_t* pImage, CBgraFrame* pFrame, bool bIsRGBA)
		{
			const opj_image_comp_t* pComponents = pImage->comps;
			const OPJ_UINT32 nComponents = std::min(pImage->numcomps, c_nMaxComponents);
			if (0 == nComponents)
				return false;

			OPJ_UINT32 nWidth = 0;
			OPJ_UINT32 nHeight = 0;
			for (OPJ_UINT32 i = 0; i < nComponents; ++i)
			{
				const opj_image_comp_t& oComponent = pComponents[i];
				if (!oComponent.data || 0 == oComponent.w || 0 == oComponent.h || oComponent.prec < 1 || oComponent.prec > 31)
					return false;
				nWidth = std::max(nWidth, oComponent.w);
				nHeight = std::max(nHeight, oComponent.h);
			}
			if (!IsSizeAllowed(nWidth, nHeight))
				return false;

			const bool bColor = nComponents >= 3;
			const bool bCmyk = OPJ_CLRSPC_CMYK == pImage->color_space && nComponents >= 4;
			// Raw codestreams name no color space: subsampled chroma means YCbCr
			const bool bYcc = bColor && (OPJ_CLRSPC_SYCC == pImage->color_space
										 || ((OPJ_CLRSPC_UNSPECIFIED == pImage->color_space || OPJ_CLRSPC_UNKNOWN == pImage->color_space)
											 && (pComponents[1].dx > pComponents[0].dx || pComponents[1].dy > pComponents[0].dy)));

			int nAlpha = -1;
			for (OPJ_UINT32 i = 0; i < nComponents && nAlpha < 0; ++i)
			{
				if (pComponents[i].alpha)
					nAlpha = (int)i;
			}
			if (nAlpha < 0 && (2 == nComponents || (4 == nComponents && !bCmyk)))
				nAlpha = (int)nComponents - 1;

			BYTE* pData = new BYTE[4 * (size_t)nWidth * nHeight];
			BYTE* pPixel = pData;
			const OPJ_INT32* arRows[c_nMaxComponents];
			BYTE arValues[c_nMaxComponents];

			for (OPJ_UINT32 nY = 0; nY < nHeight; ++nY)
			{
				for (OPJ_UINT32 i = 0; i < nComponents; ++i)
					arRows[i] = pComponents[i].data + (size_t)Scale(nY, pComponents[i].h, nHeight) * pComponents[i].w;

				for (OPJ_UINT32 nX = 0; nX < nWidth; ++nX, pPixel += 4)
				{
					for (OPJ_UINT32 i = 0; i < nComponents; ++i)
						arValues[i] = To8Bit(arRows[i][Scale(nX, pComponents[i].w, nWidth)], pComponents[i]);

					BYTE nR = arValues[0], nG = arValues[0], nB = arValues[0];
					if (bYcc)
					{
						const float fY = arValues[0], fCb = arValues[1] - 128.0f, fCr = arValues[2] - 128.0f;
						nR = ClampToByte(fY + 1.402f * fCr);
						nG = ClampToByte(fY - 0.344136f * fCb - 0.714136f * fCr);
						nB = ClampToByte(fY + 1.772f * fCb);
					}
					else if (bCmyk)
					{
						const int nK = 255 - arValues[3];
						nR = (BYTE)((255 - arValues[0]) * nK / 255);
						nG = (BYTE)((255 - arValues[1]) * nK / 255);
						nB = (BYTE)((255 - arValues[2]) * nK / 255);
					}
					else if (bColor)
					{
						nG = arValues[1];
						nB = arValues[2];
					}

					pPixel[0] = bIsRGBA ? nR : nB;
					pPixel[1] = nG;
					pPixel[2] = bIsRGBA ? nB : nR;
					pPixel[3] = nAlpha < 0 ? 255 : arValues[nAlpha];
				}
			}

			pFrame->put_Width((int)nWidth);
			pFrame->put_Height((int)nHeight);
			pFrame->put_Stride(4 * (int)nWidth);
			pFrame->put_Data(pData);
			return true;
		}
	}

	bool Open(CBgraFrame* pFrame, const BYTE* pBuffer, size_t nSize, bool bIsRGBA)
	{
		if (!pBuffer || 0 == nSize)
			return false;

		opj_image_t* pImage = DecodeImage(pBuffer, nSize);
		if (!pImage)
			return false;

		const bool bResult = ImageToFrame(pImage, pFrame, bIsRGBA);
		opj_image_destroy(pImage);
		return bResult;
	}

	bool Open(CBgraFrame* pFrame, const std::wstring& sFileName, bool bIsRGBA)
	{
		BYTE* pBuffer = NULL;
		DWORD nSize = 0;
		if (!NSFile::CFileBinary::ReadAllBytes(sFileName, &pBuffer, nSize))
			return false;

		const bool bResult = Open(pFrame, pBuffer, nSize, bIsRGBA);
		delete[] pBuffer;
		return bResult;
	}
}
