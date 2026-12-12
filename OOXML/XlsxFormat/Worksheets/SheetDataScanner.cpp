/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#include "SheetDataScanner.h"

#include "SheetData.h"

#include "../../../DesktopEditor/common/File.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <cstring>

namespace OOX
{
	namespace Spreadsheet
	{
		namespace SheetDataScan
		{
			namespace
			{
				// Limits of the subset. libxml2 (without XML_PARSE_HUGE, as CXmlLiteReader uses it) stops at 10,000,000
				// bytes of text or attribute value, 50,000 bytes of name and 256 levels of nesting; these stay well below.
				const size_t c_nMaxName = 1000;
				const size_t c_nMaxRun = 1000000;   // text between two tags, or one attribute value, in bytes
				const size_t c_nMaxDepth = 200;
				const size_t c_nMaxAttributes = 256;

				std::atomic<int> g_nOverride(-1);

				struct CTables
				{
					// Bytes below 0x80 that stand for themselves and need no attention: in text, in attribute values.
					unsigned char text[256];
					unsigned char attribute[256];
					// 1: may start a name, 2: may continue a name (the colon is handled apart).
					unsigned char name[256];
					// Bytes DecodeAttributeInPlace copies as they are (every byte but '&' and the white space it replaces).
					unsigned char plainAttribute[256];

					CTables()
					{
						memset(text, 0, sizeof(text));
						memset(attribute, 0, sizeof(attribute));
						memset(name, 0, sizeof(name));
						memset(plainAttribute, 1, sizeof(plainAttribute));
						plainAttribute['&'] = plainAttribute['\r'] = plainAttribute['\n'] = plainAttribute['\t'] = 0;
						for (int c = 0x20; c < 0x80; ++c)
						{
							text[c] = 1;
							attribute[c] = 1;
						}
						const int arWhite[] = { '\t', '\n', '\r' };
						for (int c : arWhite)
						{
							text[c] = 1;
							attribute[c] = 1;
						}
						text['<'] = text['&'] = text['>'] = 0;
						attribute['<'] = attribute['&'] = attribute['"'] = attribute['\''] = 0;

						for (int c = 'a'; c <= 'z'; ++c)
							name[c] = 1;
						for (int c = 'A'; c <= 'Z'; ++c)
							name[c] = 1;
						name['_'] = 1;
						for (int c = '0'; c <= '9'; ++c)
							name[c] = 2;
						name['.'] = name['-'] = 2;
					}
				};
				const CTables g_oTables;

				inline bool IsSpace(char c)
				{
					return c == ' ' || c == '\t' || c == '\n' || c == '\r';
				}
				inline bool IsNameStart(char c)
				{
					return g_oTables.name[(unsigned char)c] == 1;
				}
				inline bool IsNameChar(char c)
				{
					return g_oTables.name[(unsigned char)c] != 0;
				}
				inline bool IsXmlChar(unsigned int c)
				{
					return c == 0x9 || c == 0xA || c == 0xD || (c >= 0x20 && c <= 0xD7FF) || (c >= 0xE000 && c <= 0xFFFD) ||
						(c >= 0x10000 && c <= 0x10FFFF);
				}

				// p points at a byte >= 0x80. Returns the length of the UTF-8 sequence there, or 0 when it is not well-formed
				// UTF-8 or not a character XML allows (surrogates, U+FFFE, U+FFFF).
				inline size_t Utf8Length(const char* p, const char* pEnd)
				{
					const unsigned char* s = (const unsigned char*)p;
					const size_t nLeft = pEnd - p;
					const unsigned int c = s[0];
					if (c < 0xC2)
						return 0;
					if (c < 0xE0)
						return (nLeft >= 2 && (s[1] & 0xC0) == 0x80) ? 2 : 0;
					if (c < 0xF0)
					{
						if (nLeft < 3 || (s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80)
							return 0;
						if (c == 0xE0 && s[1] < 0xA0)
							return 0;   // overlong
						if (c == 0xED && s[1] >= 0xA0)
							return 0;   // surrogate
						if (c == 0xEF && s[1] == 0xBF && (s[2] == 0xBE || s[2] == 0xBF))
							return 0;   // U+FFFE, U+FFFF
						return 3;
					}
					if (c < 0xF5)
					{
						if (nLeft < 4 || (s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80 || (s[3] & 0xC0) != 0x80)
							return 0;
						if (c == 0xF0 && s[1] < 0x90)
							return 0;   // overlong
						if (c == 0xF4 && s[1] >= 0x90)
							return 0;   // above U+10FFFF
						return 4;
					}
					return 0;
				}

				// p points at '&'. Returns the character the reference stands for and moves p past its ';', or returns 0 (and
				// leaves p) when it is not a predefined entity or a numeric reference to a character XML allows.
				unsigned int ParseReference(const char*& p, const char* pEnd)
				{
					const char* q = p + 1;
					if (q < pEnd && *q == '#')
					{
						++q;
						unsigned int nValue = 0;
						int nDigits = 0;
						if (q < pEnd && *q == 'x')
						{
							++q;
							for (; q < pEnd && nDigits <= 8; ++q, ++nDigits)
							{
								const char c = *q;
								unsigned int nDigit;
								if (c >= '0' && c <= '9')
									nDigit = c - '0';
								else if (c >= 'a' && c <= 'f')
									nDigit = c - 'a' + 10;
								else if (c >= 'A' && c <= 'F')
									nDigit = c - 'A' + 10;
								else
									break;
								nValue = nValue * 16 + nDigit;
							}
						}
						else
						{
							for (; q < pEnd && nDigits <= 8; ++q, ++nDigits)
							{
								const char c = *q;
								if (c < '0' || c > '9')
									break;
								nValue = nValue * 10 + (c - '0');
							}
						}
						if (nDigits == 0 || nDigits > 8 || q >= pEnd || *q != ';' || !IsXmlChar(nValue))
							return 0;
						p = q + 1;
						return nValue;
					}
					const size_t nLeft = pEnd - q;
					if (nLeft >= 3 && q[2] == ';')
					{
						if (q[0] == 'l' && q[1] == 't')
						{
							p = q + 3;
							return '<';
						}
						if (q[0] == 'g' && q[1] == 't')
						{
							p = q + 3;
							return '>';
						}
					}
					if (nLeft >= 4 && 0 == memcmp(q, "amp;", 4))
					{
						p = q + 4;
						return '&';
					}
					if (nLeft >= 5 && 0 == memcmp(q, "quot;", 5))
					{
						p = q + 5;
						return '"';
					}
					if (nLeft >= 5 && 0 == memcmp(q, "apos;", 5))
					{
						p = q + 5;
						return '\'';
					}
					return 0;
				}

				// The decoders below give the value libxml2 reports for raw text or a raw attribute value: references
				// replaced, line ends normalized (CR LF and a lone CR become LF), and in attribute values every tab, LF and
				// CR becomes a space. They write the value over its source and return its new end. The value never grows: a
				// reference is at least as long as the UTF-8 of its character, and a CR LF pair becomes one byte.

				// Writes the character a reference stands for as UTF-8 at pOut and returns the end.
				inline char* WriteUtf8(char* pOut, unsigned int nChar)
				{
					if (nChar < 0x80)
					{
						*pOut++ = (char)nChar;
					}
					else if (nChar < 0x800)
					{
						*pOut++ = (char)(0xC0 | (nChar >> 6));
						*pOut++ = (char)(0x80 | (nChar & 0x3F));
					}
					else if (nChar < 0x10000)
					{
						*pOut++ = (char)(0xE0 | (nChar >> 12));
						*pOut++ = (char)(0x80 | ((nChar >> 6) & 0x3F));
						*pOut++ = (char)(0x80 | (nChar & 0x3F));
					}
					else
					{
						*pOut++ = (char)(0xF0 | (nChar >> 18));
						*pOut++ = (char)(0x80 | ((nChar >> 12) & 0x3F));
						*pOut++ = (char)(0x80 | ((nChar >> 6) & 0x3F));
						*pOut++ = (char)(0x80 | (nChar & 0x3F));
					}
					return pOut;
				}

				inline char* FindOrEnd(char* p, char* pEnd, char c)
				{
					void* pFound = memchr(p, c, pEnd - p);
					return pFound ? (char*)pFound : pEnd;
				}

				// Element text, where only '&' and CR are replaced. Formulas are long and carry a few references (&quot;
				// around every string), so the bytes between them are found with memchr and moved as runs.
				char* DecodeTextInPlace(char* pBegin, char* pEnd)
				{
					char* pAmp = FindOrEnd(pBegin, pEnd, '&');
					char* pCR = FindOrEnd(pBegin, pEnd, '\r');
					char* p = (std::min)(pAmp, pCR);
					char* pOut = p;
					while (p < pEnd)
					{
						// p is at a '&' or a CR.
						if (*p == '&')
						{
							const char* q = p;
							const unsigned int nChar = ParseReference(q, pEnd);
							if (0 == nChar)
							{
								// Never on checked content; keep the byte rather than lose it.
								*pOut++ = '&';
								++p;
							}
							else
							{
								// The UTF-8 is never longer than the reference, so this stays behind the read position.
								pOut = WriteUtf8(pOut, nChar);
								p += q - p;
							}
						}
						else
						{
							*pOut++ = '\n';
							++p;
							if (p < pEnd && *p == '\n')
								++p;
						}
						if (pAmp < p)
							pAmp = FindOrEnd(p, pEnd, '&');
						if (pCR < p)
							pCR = FindOrEnd(p, pEnd, '\r');
						char* pNext = (std::min)(pAmp, pCR);
						memmove(pOut, p, pNext - p);
						pOut += pNext - p;
						p = pNext;
					}
					return pOut;
				}

				// An attribute value: '&', CR, LF and tab are replaced. Values are short, so this goes byte by byte.
				char* DecodeAttributeInPlace(char* pBegin, char* pEnd)
				{
					const unsigned char* pTable = g_oTables.plainAttribute;
					char* p = pBegin;
					while (p < pEnd && pTable[(unsigned char)*p])
						++p;
					char* pOut = p;
					while (p < pEnd)
					{
						const char c = *p;
						if (pTable[(unsigned char)c])
						{
							*pOut++ = *p++;
						}
						else if (c == '&')
						{
							const char* q = p;
							const unsigned int nChar = ParseReference(q, pEnd);
							if (0 == nChar)
							{
								// Never on checked content; keep the byte rather than lose it.
								*pOut++ = '&';
								++p;
							}
							else
							{
								// The UTF-8 is never longer than the reference, so this stays behind the read position.
								pOut = WriteUtf8(pOut, nChar);
								p += q - p;
							}
						}
						else if (c == '\r')
						{
							*pOut++ = ' ';
							++p;
							if (p < pEnd && *p == '\n')
								++p;
						}
						else
						{
							*pOut++ = ' ';   // LF or tab in an attribute value
							++p;
						}
					}
					return pOut;
				}

				// Mirrors the encoding sniffing of CXmlLiteReader_Private::FromFile. True when FromFile would convert the bytes
				// before libxml2 sees them (or when the sniffing finds something odd); such documents stay with libxml2.
				bool WouldTranscode(const char* pData, size_t nLen)
				{
					const std::string sStart(pData, (std::min)(nLen, (size_t)256));
					const size_t nEncoding = sStart.find("encoding=");
					if (nEncoding == std::string::npos)
						return false;
					const size_t nQuote = sStart.find('"', nEncoding);
					if (nQuote == std::string::npos)
						return true;
					const size_t nQuoteEnd = sStart.find('"', nQuote + 1);
					if (nQuoteEnd == std::string::npos)
						return true;
					std::string sEncoding = sStart.substr(nQuote + 1, nQuoteEnd - nQuote - 1);
					std::transform(sEncoding.begin(), sEncoding.end(), sEncoding.begin(), [](unsigned char c) { return (char)tolower(c); });
					return sEncoding.find("utf") == std::string::npos;
				}

				// memcmp for the short names of a worksheet, without the call.
				inline bool Equal(const char* a, const char* b, size_t n)
				{
					for (size_t i = 0; i < n; ++i)
					{
						if (a[i] != b[i])
							return false;
					}
					return true;
				}

				struct CName
				{
					const char* p;
					size_t n;
					size_t nColon;   // index of the colon, n when there is no prefix

					bool HasPrefix() const
					{
						return nColon < n;
					}
					bool PrefixIs(const char* s, size_t nLen) const
					{
						return nColon == nLen && Equal(p, s, nLen);
					}
					bool LocalIs(const char* s, size_t nLen) const
					{
						const size_t nStart = HasPrefix() ? nColon + 1 : 0;
						return n - nStart == nLen && Equal(p + nStart, s, nLen);
					}
					bool Is(const char* s, size_t nLen) const
					{
						return n == nLen && Equal(p, s, nLen);
					}
					bool SameLocal(const CName& o) const
					{
						const size_t nStart = HasPrefix() ? nColon + 1 : 0;
						const size_t nOtherStart = o.HasPrefix() ? o.nColon + 1 : 0;
						return n - nStart == o.n - nOtherStart && Equal(p + nStart, o.p + nOtherStart, n - nStart);
					}
				};

				// Pass 1.
				class CChecker
				{
				public:
					CChecker(const char* pData, size_t nLen) : m_pBegin(pData), m_p(pData), m_pEnd(pData + nLen)
					{
					}

					EResult Run(CPlan& oPlan)
					{
						if (!Prolog() || !StartTag(true))
							return resultUnsupported;
						while (!m_arOpen.empty())
						{
							if (!Text() || m_pEnd - m_p < 2)
								return resultUnsupported;
							if (m_p[1] == '/')
							{
								if (!EndTag())
									return resultUnsupported;
							}
							else if (m_p[1] == '!' || m_p[1] == '?')
							{
								return resultUnsupported;   // comment, CDATA section, DTD or processing instruction
							}
							else if (!StartTag(false))
							{
								return resultUnsupported;
							}
						}
						SkipSpace();
						if (m_p != m_pEnd)
							return resultUnsupported;
						if (!m_bWorksheet || !m_bFound || m_bEmptySheetData)
							return resultNoSheetData;
						oPlan = m_oPlan;
						return resultScan;
					}

				private:
					struct CAttr
					{
						CName oName;
						const char* pValue;
						size_t nValue;
						bool bDeclaration;   // xmlns or xmlns:*
					};

					void SkipSpace()
					{
						while (m_p < m_pEnd && IsSpace(*m_p))
							++m_p;
					}

					bool Prolog()
					{
						if (m_pEnd - m_p >= 3 && (unsigned char)m_p[0] == 0xEF && (unsigned char)m_p[1] == 0xBB && (unsigned char)m_p[2] == 0xBF)
							m_p += 3;
						if (m_pEnd - m_p >= 6 && 0 == memcmp(m_p, "<?xml", 5) && IsSpace(m_p[5]))
						{
							if (!XmlDeclaration())
								return false;
						}
						SkipSpace();
						return m_pEnd - m_p >= 2 && m_p[0] == '<' && m_p[1] != '!' && m_p[1] != '?' && m_p[1] != '/';
					}

					// " name = 'value'" in the XML declaration. Requires the leading white space.
					bool PseudoAttribute(const char* sName, const char*& pValue, size_t& nValue)
					{
						const char* pStart = m_p;
						SkipSpace();
						const size_t nName = strlen(sName);
						if (m_p == pStart || (size_t)(m_pEnd - m_p) < nName || 0 != memcmp(m_p, sName, nName))
							return false;
						m_p += nName;
						SkipSpace();
						if (m_p >= m_pEnd || *m_p != '=')
							return false;
						++m_p;
						SkipSpace();
						if (m_p >= m_pEnd || (*m_p != '"' && *m_p != '\''))
							return false;
						const char chQuote = *m_p++;
						pValue = m_p;
						while (m_p < m_pEnd && *m_p != chQuote)
						{
							const char c = *m_p;
							if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
								return false;
							++m_p;
						}
						if (m_p >= m_pEnd)
							return false;
						nValue = m_p - pValue;
						++m_p;
						return true;
					}

					bool XmlDeclaration()
					{
						m_p += 5;
						const char* pValue = nullptr;
						size_t nValue = 0;
						if (!PseudoAttribute("version", pValue, nValue) || nValue != 3 || 0 != memcmp(pValue, "1.0", 3))
							return false;
						const char* pSaved = m_p;
						if (PseudoAttribute("encoding", pValue, nValue))
						{
							if (nValue != 5)
								return false;
							for (size_t i = 0; i < 5; ++i)
							{
								if (tolower((unsigned char)pValue[i]) != "utf-8"[i])
									return false;
							}
						}
						else
						{
							m_p = pSaved;
						}
						pSaved = m_p;
						if (PseudoAttribute("standalone", pValue, nValue))
						{
							if (!(nValue == 3 && 0 == memcmp(pValue, "yes", 3)) && !(nValue == 2 && 0 == memcmp(pValue, "no", 2)))
								return false;
						}
						else
						{
							m_p = pSaved;
						}
						SkipSpace();
						if (m_pEnd - m_p < 2 || m_p[0] != '?' || m_p[1] != '>')
							return false;
						m_p += 2;
						return true;
					}

					bool Name(CName& oName)
					{
						const char* pStart = m_p;
						if (m_p >= m_pEnd || !IsNameStart(*m_p))
							return false;
						++m_p;
						size_t nColon = 0;
						bool bColon = false;
						while (m_p < m_pEnd)
						{
							const char c = *m_p;
							if (IsNameChar(c))
							{
								++m_p;
							}
							else if (c == ':')
							{
								if (bColon)
									return false;
								bColon = true;
								nColon = m_p - pStart;
								++m_p;
								if (m_p >= m_pEnd || !IsNameStart(*m_p))
									return false;
								++m_p;
							}
							else
							{
								break;
							}
						}
						oName.p = pStart;
						oName.n = m_p - pStart;
						oName.nColon = bColon ? nColon : oName.n;
						return oName.n <= c_nMaxName;
					}

					// Character data up to the next '<' (or the end).
					bool Text()
					{
						const char* pStart = m_p;
						const unsigned char* pTable = g_oTables.text;
						while (m_p < m_pEnd)
						{
							const unsigned char c = (unsigned char)*m_p;
							if (pTable[c])
							{
								++m_p;
							}
							else if (c == '<')
							{
								break;
							}
							else if (c == '&')
							{
								if (0 == ParseReference(m_p, m_pEnd))
									return false;
							}
							else if (c == '>')
							{
								if (m_p - pStart >= 2 && m_p[-1] == ']' && m_p[-2] == ']')
									return false;   // "]]>" is not allowed in character data
								++m_p;
							}
							else if (c >= 0x80)
							{
								const size_t nLen = Utf8Length(m_p, m_pEnd);
								if (0 == nLen)
									return false;
								m_p += nLen;
							}
							else
							{
								return false;   // a control character
							}
						}
						return (size_t)(m_p - pStart) <= c_nMaxRun;
					}

					bool AttributeValue(char chQuote)
					{
						const char* pStart = m_p;
						const unsigned char* pTable = g_oTables.attribute;
						while (m_p < m_pEnd)
						{
							const unsigned char c = (unsigned char)*m_p;
							if (pTable[c])
							{
								++m_p;
							}
							else if (c == (unsigned char)chQuote)
							{
								return (size_t)(m_p - pStart) <= c_nMaxRun;
							}
							else if (c == '"' || c == '\'')
							{
								++m_p;   // the other quote
							}
							else if (c == '&')
							{
								if (0 == ParseReference(m_p, m_pEnd))
									return false;
							}
							else if (c >= 0x80)
							{
								const size_t nLen = Utf8Length(m_p, m_pEnd);
								if (0 == nLen)
									return false;
								m_p += nLen;
							}
							else
							{
								return false;   // '<' or a control character
							}
						}
						return false;
					}

					bool IsDeclared(const char* p, size_t n) const
					{
						for (size_t i = m_arPrefixes.size(); i > 0; --i)
						{
							const std::pair<const char*, size_t>& oPrefix = m_arPrefixes[i - 1];
							if (oPrefix.second == n && 0 == memcmp(oPrefix.first, p, n))
								return true;
						}
						return false;
					}

					static bool IsNamespaceDeclaration(const CName& oName)
					{
						return oName.Is("xmlns", 5) || oName.PrefixIs("xmlns", 5);
					}

					static bool IsReservedNamespace(const char* p, size_t n)
					{
						static const char c_sXml[] = "http://www.w3.org/XML/1998/namespace";
						static const char c_sXmlns[] = "http://www.w3.org/2000/xmlns/";
						return (n == sizeof(c_sXml) - 1 && 0 == memcmp(p, c_sXml, n)) || (n == sizeof(c_sXmlns) - 1 && 0 == memcmp(p, c_sXmlns, n));
					}

					bool StartTag(bool bRoot)
					{
						++m_p;   // '<'
						CName oName;
						if (!Name(oName))
							return false;

						m_arAttributes.clear();
						bool bEmpty = false;
						for (;;)
						{
							const char* pBeforeSpace = m_p;
							SkipSpace();
							if (m_p >= m_pEnd)
								return false;
							if (*m_p == '>')
							{
								++m_p;
								break;
							}
							if (*m_p == '/')
							{
								if (m_pEnd - m_p < 2 || m_p[1] != '>')
									return false;
								m_p += 2;
								bEmpty = true;
								break;
							}
							if (m_p == pBeforeSpace)
								return false;   // attributes have to be separated by white space

							CAttr oAttr;
							if (!Name(oAttr.oName))
								return false;
							oAttr.bDeclaration = IsNamespaceDeclaration(oAttr.oName);
							SkipSpace();
							if (m_p >= m_pEnd || *m_p != '=')
								return false;
							++m_p;
							SkipSpace();
							if (m_p >= m_pEnd || (*m_p != '"' && *m_p != '\''))
								return false;
							const char chQuote = *m_p++;
							oAttr.pValue = m_p;
							if (!AttributeValue(chQuote))
								return false;
							oAttr.nValue = m_p - oAttr.pValue;
							++m_p;   // closing quote
							if (m_arAttributes.size() >= c_nMaxAttributes)
								return false;
							m_arAttributes.push_back(oAttr);
						}

						// Namespaces: the declarations of this element are in scope for the element itself.
						const size_t nScope = m_arPrefixes.size();
						for (const CAttr& oAttr : m_arAttributes)
						{
							if (!oAttr.bDeclaration)
								continue;
							// libxml2 reports a namespace error for the reserved namespace names and drops the declaration.
							// References would have to be decoded before that comparison; real files do not use them here.
							if (nullptr != memchr(oAttr.pValue, '&', oAttr.nValue) || IsReservedNamespace(oAttr.pValue, oAttr.nValue))
								return false;
							if (!oAttr.oName.PrefixIs("xmlns", 5))
								continue;
							const char* pPrefix = oAttr.oName.p + 6;
							const size_t nPrefix = oAttr.oName.n - 6;
							if ((nPrefix == 3 && 0 == memcmp(pPrefix, "xml", 3)) || (nPrefix == 5 && 0 == memcmp(pPrefix, "xmlns", 5)) || 0 == oAttr.nValue)
								return false;
							m_arPrefixes.push_back(std::make_pair(pPrefix, nPrefix));
						}
						if (oName.HasPrefix() && (oName.PrefixIs("xml", 3) || oName.PrefixIs("xmlns", 5) || !IsDeclared(oName.p, oName.nColon)))
							return false;
						for (size_t i = 0; i < m_arAttributes.size(); ++i)
						{
							const CName& oAttrName = m_arAttributes[i].oName;
							const bool bDeclaration = m_arAttributes[i].bDeclaration;
							if (!bDeclaration && oAttrName.HasPrefix() && !oAttrName.PrefixIs("xml", 3) && !IsDeclared(oAttrName.p, oAttrName.nColon))
								return false;
							for (size_t j = 0; j < i; ++j)
							{
								const CName& oOther = m_arAttributes[j].oName;
								if (bDeclaration != m_arAttributes[j].bDeclaration)
									continue;
								// Two attributes with the same local name might be the same expanded name; stay on the safe side.
								if (bDeclaration ? oAttrName.Is(oOther.p, oOther.n) : oAttrName.SameLocal(oOther))
									return false;
							}
						}

						const size_t nParentDepth = m_arOpen.size();
						if (bRoot)
						{
							m_bWorksheet = oName.LocalIs("worksheet", 9);
						}
						else if (nParentDepth == 1 && !m_bFound && oName.LocalIs("sheetData", 9))
						{
							m_bFound = true;
							if (bEmpty)
							{
								m_bEmptySheetData = true;
							}
							else
							{
								m_oPlan.nContentBegin = m_p - m_pBegin;
								m_nSheetDataDepth = nParentDepth + 1;
							}
						}
						else if (0 != m_nSheetDataDepth && nParentDepth >= m_nSheetDataDepth)
						{
							// Shapes whose libxml2 handling depends on reader details stay with libxml2.
							if (0 != m_nValueDepth)
								return false;
							const size_t nLocalStart = oName.HasPrefix() ? oName.nColon + 1 : 0;
							const size_t nLocal = oName.n - nLocalStart;
							const char* pLocal = oName.p + nLocalStart;
							if (nLocal == 2 && pLocal[0] == 'i' && pLocal[1] == 's')
								return false;
							const bool bValue = (nLocal == 1 && pLocal[0] == 'v');
							if (bValue || (nLocal == 1 && pLocal[0] == 'f'))
							{
								if (!bEmpty)
								{
									m_nValueDepth = nParentDepth + 1;
								}
								else if (bValue)
								{
									for (const CAttr& oAttr : m_arAttributes)
									{
										if (oAttr.oName.Is("xml:space", 9))
											return false;
									}
								}
							}
						}

						if (bEmpty)
						{
							m_arPrefixes.resize(nScope);
						}
						else
						{
							if (nParentDepth + 1 > c_nMaxDepth)
								return false;
							m_arOpen.push_back(oName);
							m_arScopes.push_back(nScope);
						}
						return true;
					}

					bool EndTag()
					{
						const char* pTagStart = m_p;
						m_p += 2;   // "</"
						// The name has to be the one of the open element, which StartTag checked: compare the bytes and
						// make sure the name ends there.
						if (m_arOpen.empty())
							return false;
						const CName& oOpen = m_arOpen.back();
						if ((size_t)(m_pEnd - m_p) <= oOpen.n || 0 != memcmp(m_p, oOpen.p, oOpen.n))
							return false;
						m_p += oOpen.n;
						if (IsNameChar(*m_p) || *m_p == ':')
							return false;
						SkipSpace();
						if (m_p >= m_pEnd || *m_p != '>')
							return false;
						++m_p;

						const size_t nDepth = m_arOpen.size();
						if (m_nValueDepth == nDepth)
							m_nValueDepth = 0;
						if (m_nSheetDataDepth == nDepth)
						{
							m_oPlan.nContentEnd = pTagStart - m_pBegin;
							m_nSheetDataDepth = 0;
						}
						m_arPrefixes.resize(m_arScopes.back());
						m_arScopes.pop_back();
						m_arOpen.pop_back();
						return true;
					}

					const char* m_pBegin;
					const char* m_p;
					const char* m_pEnd;
					std::vector<CName> m_arOpen;
					std::vector<std::pair<const char*, size_t>> m_arPrefixes;
					std::vector<size_t> m_arScopes;
					std::vector<CAttr> m_arAttributes;
					bool m_bWorksheet = false;
					bool m_bFound = false;
					bool m_bEmptySheetData = false;
					size_t m_nSheetDataDepth = 0;   // depth of the open sheetData element, 0 when none is open
					size_t m_nValueDepth = 0;       // depth of an open <v> or <f> inside it, 0 when none is open
					CPlan m_oPlan;
				};
			}

			bool IsEnabled()
			{
				const int nOverride = g_nOverride.load(std::memory_order_relaxed);
				if (nOverride >= 0)
					return nOverride != 0;
				static const bool bEnabled = []()
				{
					const char* sValue = std::getenv("EO_X2T_SHEETDATA_SCANNER");
					return !(sValue && 0 == strcmp(sValue, "0"));
				}();
				return bEnabled;
			}
			void SetEnabledOverride(int nOverride)
			{
				g_nOverride.store(nOverride, std::memory_order_relaxed);
			}

			EResult Check(const char* pData, size_t nLen, CPlan& oPlan)
			{
				CChecker oChecker(pData, nLen);
				return oChecker.Run(oPlan);
			}

			// ------------------------------------------------------------------------------------------------------------

			CDocument::CDocument() : m_nLen(0), m_nStart(0)
			{
			}
			CDocument::~CDocument()
			{
			}
			bool CDocument::Open(const std::wstring& sPath)
			{
				NSFile::CFileBinary oFile;
				if (!oFile.OpenFile(sPath))
					return false;
				const long long nSize = (long long)oFile.GetFileSize();
				// libxml2 takes the length as an int; bigger documents keep the old path.
				if (nSize <= 0 || nSize > INT_MAX)
				{
					oFile.CloseFile();
					return false;
				}
				m_pData.reset(new char[(size_t)nSize]);
				// The start of the file first. Generators that write inline strings (Apache POI's streaming writer among
				// them) write them from the first rows on, and Check() refuses them; such a sheet is left to libxml2
				// before the rest of it is read, so it is not read twice. Refusing is always safe (libxml2 reads the
				// file as before), so a false match, such as the word in a cell, only costs the speedup.
				// nSize is in (0, INT_MAX] here, so it fits a DWORD.
				const DWORD nTotal = (DWORD)nSize;
				const DWORD c_nProbe = 1 << 20;
				const DWORD nFirst = nTotal > c_nProbe ? c_nProbe : nTotal;
				DWORD dwRead = 0;
				oFile.ReadFile((BYTE*)m_pData.get(), nFirst, dwRead);
				bool bRead = (dwRead == nFirst);
				if (bRead && nFirst < nTotal)
				{
					// Found by its capital 'S', which is rare in worksheet XML.
					static const char c_sInline[] = "inlineStr";
					const size_t nBeforeS = 6;
					const char* const pBegin = m_pData.get();
					const char* const pEnd = pBegin + nFirst;
					for (const char* p = pBegin + nBeforeS; p < pEnd;)
					{
						p = (const char*)memchr(p, 'S', pEnd - p);
						if (p == nullptr || pEnd - p < 3)
							break;
						if (0 == memcmp(p - nBeforeS, c_sInline, sizeof(c_sInline) - 1))
						{
							bRead = false;
							break;
						}
						++p;
					}
					if (bRead)
					{
						dwRead = 0;
						oFile.ReadFile((BYTE*)m_pData.get() + nFirst, nTotal - nFirst, dwRead);
						bRead = (dwRead == nTotal - nFirst);
					}
				}
				oFile.CloseFile();
				if (!bRead)
				{
					m_pData.reset();
					return false;
				}
				m_nLen = (size_t)nSize;
				return Prepare();
			}
			bool CDocument::OpenData(const char* pData, size_t nLen)
			{
				if (0 == nLen || nLen > INT_MAX)
					return false;
				m_pData.reset(new char[nLen]);
				memcpy(m_pData.get(), pData, nLen);
				m_nLen = nLen;
				return Prepare();
			}
			bool CDocument::Prepare()
			{
				// The same left trim as CXmlLiteReader::FromFile.
				size_t nStart = 0;
				while (nStart < m_nLen)
				{
					const char c = m_pData[nStart];
					if (c != 0 && c != '\n' && c != '\t' && c != ' ')
						break;
					++nStart;
				}
				const char* pXml = m_pData.get() + nStart;
				const size_t nXml = m_nLen - nStart;
				CPlan oPlan;
				if (WouldTranscode(pXml, nXml) || resultScan != Check(pXml, nXml, oPlan))
				{
					m_pData.reset();
					m_nLen = 0;
					return false;
				}
				m_nStart = nStart;
				m_oPlan = oPlan;
				m_sStripped.reserve(oPlan.nContentBegin + (nXml - oPlan.nContentEnd));
				m_sStripped.assign(pXml, oPlan.nContentBegin);
				m_sStripped.append(pXml + oPlan.nContentEnd, nXml - oPlan.nContentEnd);
				return true;
			}
			const std::string& CDocument::GetStrippedXml() const
			{
				return m_sStripped;
			}
			void CDocument::ReleaseStrippedXml()
			{
				std::string().swap(m_sStripped);
			}
			char* CDocument::GetContentBegin()
			{
				return m_pData.get() + m_nStart + m_oPlan.nContentBegin;
			}
			char* CDocument::GetContentEnd()
			{
				return m_pData.get() + m_nStart + m_oPlan.nContentEnd;
			}

			namespace
			{
				// memchr for the short distances of pass 2 (a value, an end tag): a few bytes inline, memchr after that.
				inline char* FindByte(char* p, char* pEnd, char c)
				{
					char* pInline = (pEnd - p > 16) ? p + 16 : pEnd;
					for (; p < pInline; ++p)
					{
						if (*p == c)
							return p;
					}
					if (p == pEnd)
						return nullptr;
					return (char*)memchr(p, c, pEnd - p);
				}
			}

			// ------------------------------------------------------------------------------------------------------------
			// Pass 2. The content passed Check(), so the code below can assume well-formed markup in the subset. It still
			// never reads outside [m_p, m_pEnd).

			CReader::CReader(char* pBegin, char* pEnd) :
				m_p(pBegin), m_pEnd(pEnd), m_bInRow(false), m_bRowEmpty(true), m_bCellPending(false)
			{
				m_oTag.pLocal = pBegin;
				m_oTag.nLocal = 0;
				m_oTag.bEmpty = true;
				m_sText.reserve(1024);
			}

			void CReader::SkipText()
			{
				if (m_p < m_pEnd && *m_p == '<')
					return;   // the usual case: tags follow each other without text
				char* pFound = FindByte(m_p, m_pEnd, '<');
				m_p = pFound ? pFound : m_pEnd;
			}
			void CReader::SkipEndTag()
			{
				char* pFound = FindByte(m_p, m_pEnd, '>');
				m_p = pFound ? pFound + 1 : m_pEnd;
			}
			void CReader::ParseStartTag()
			{
				m_oTag.arAttributes.clear();
				m_oTag.bEmpty = false;
				char* p = m_p + 1;
				const char* pName = p;
				while (p < m_pEnd && !IsSpace(*p) && *p != '/' && *p != '>')
					++p;
				const void* pColon = memchr(pName, ':', p - pName);
				m_oTag.pLocal = pColon ? (const char*)pColon + 1 : pName;
				m_oTag.nLocal = p - m_oTag.pLocal;
				for (;;)
				{
					while (p < m_pEnd && IsSpace(*p))
						++p;
					if (p >= m_pEnd)
						break;
					if (*p == '>')
					{
						++p;
						break;
					}
					if (*p == '/')
					{
						m_oTag.bEmpty = true;
						p = (std::min)(p + 2, m_pEnd);
						break;
					}
					CAttribute oAttribute;
					oAttribute.bDecoded = false;
					oAttribute.pName = p;
					while (p < m_pEnd && *p != '=' && !IsSpace(*p))
						++p;
					oAttribute.nName = p - oAttribute.pName;
					while (p < m_pEnd && *p != '"' && *p != '\'')
						++p;
					if (p >= m_pEnd)
						break;
					const char chQuote = *p++;
					char* pQuote = FindByte(p, m_pEnd, chQuote);
					if (!pQuote)
					{
						p = m_pEnd;
						break;
					}
					oAttribute.pValue = p;
					oAttribute.nValue = pQuote - p;
					p = pQuote + 1;
					m_oTag.arAttributes.push_back(oAttribute);
				}
				m_p = p;
			}
			void CReader::SkipElement()
			{
				size_t nDepth = 1;
				while (nDepth > 0)
				{
					SkipText();
					if (m_pEnd - m_p < 2)
					{
						m_p = m_pEnd;
						return;
					}
					if (m_p[1] == '/')
					{
						SkipEndTag();
						--nDepth;
						continue;
					}
					// A start tag: find its '>' outside the quoted values.
					char* p = m_p + 1;
					char chQuote = 0;
					while (p < m_pEnd)
					{
						const char c = *p;
						if (chQuote)
						{
							const void* pQuote = memchr(p, chQuote, m_pEnd - p);
							p = pQuote ? (char*)pQuote + 1 : m_pEnd;
							chQuote = 0;
						}
						else if (c == '"' || c == '\'')
						{
							chQuote = c;
							++p;
						}
						else if (c == '>')
						{
							break;
						}
						else
						{
							++p;
						}
					}
					if (p >= m_pEnd)
					{
						m_p = m_pEnd;
						return;
					}
					if (p[-1] != '/')
						++nDepth;
					m_p = p + 1;
				}
			}
			bool CReader::IsTag(const char* sLocal, size_t nLocal) const
			{
				return m_oTag.nLocal == nLocal && 0 == memcmp(m_oTag.pLocal, sLocal, nLocal);
			}
			// The tag was parsed to its end, so the byte after a name ('=' or white space) and the closing quote of a value
			// are behind the read position and can take the terminating NUL.
			const char* CReader::AttributeName(CAttribute& oAttribute)
			{
				oAttribute.pName[oAttribute.nName] = '\0';
				return oAttribute.pName;
			}
			const char* CReader::AttributeValue(CAttribute& oAttribute)
			{
				if (!oAttribute.bDecoded)
				{
					*DecodeAttributeInPlace(oAttribute.pValue, oAttribute.pValue + oAttribute.nValue) = '\0';
					oAttribute.bDecoded = true;
				}
				return oAttribute.pValue;
			}
			const char* CReader::ReadElementText(size_t& nLen)
			{
				char* pText = m_p;
				SkipText();
				char* pTextEnd = m_p;
				if (m_pEnd - m_p >= 2 && m_p[1] == '/')
					SkipEndTag();
				else if (m_p < m_pEnd)
					SkipElement();   // never on checked content: <v> and <f> have no child elements there
				nLen = 0;
				if (pText == pTextEnd)
					return nullptr;
				if (pTextEnd == m_pEnd)
				{
					// Never on checked content (the text is followed by its end tag); no byte to terminate it in place, so
					// it is decoded in a copy.
					m_sText.assign(pText, pTextEnd - pText);
					char* pCopy = &m_sText[0];
					m_sText.resize(DecodeTextInPlace(pCopy, pCopy + m_sText.size()) - pCopy);
					nLen = strlen(m_sText.c_str());
					return m_sText.c_str();
				}
				char* pDecodedEnd = DecodeTextInPlace(pText, pTextEnd);
				*pDecodedEnd = '\0';   // over the '<' that ended the text
				nLen = pDecodedEnd - pText;
				return pText;
			}

			bool CReader::NextRow()
			{
				FinishRow();
				while (m_p < m_pEnd)
				{
					SkipText();
					if (m_p >= m_pEnd)
						break;
					if (m_pEnd - m_p >= 2 && m_p[1] == '/')
					{
						SkipEndTag();   // never on checked content
						continue;
					}
					ParseStartTag();
					if (IsTag("row", 3))
					{
						m_bRowEmpty = m_oTag.bEmpty;
						m_bInRow = !m_oTag.bEmpty;
						return true;
					}
					if (!m_oTag.bEmpty)
						SkipElement();
				}
				return false;
			}
			void CReader::ReadRow(CRowXLSB& oRow)
			{
				// Like WritingElement_ReadAttributes_StartChar: a row without attributes is left as it is.
				if (m_oTag.arAttributes.empty())
					return;
				bool bHasHt = false;
				for (CAttribute& oAttribute : m_oTag.arAttributes)
				{
					const char* sName = AttributeName(oAttribute);
					oRow.ReadAttribute(sName, AttributeValue(oAttribute), bHasHt);
				}
				oRow.EndAttributes(bHasHt);
			}
			bool CReader::IsRowEmpty() const
			{
				return m_bRowEmpty;
			}
			bool CReader::NextCell()
			{
				FinishCell();
				while (m_bInRow && m_p < m_pEnd)
				{
					SkipText();
					if (m_p >= m_pEnd)
						break;
					if (m_pEnd - m_p >= 2 && m_p[1] == '/')
					{
						SkipEndTag();   // </row>
						m_bInRow = false;
						return false;
					}
					ParseStartTag();
					if (IsTag("c", 1))
					{
						m_bCellPending = true;
						return true;
					}
					if (!m_oTag.bEmpty)
						SkipElement();
				}
				m_bInRow = false;
				return false;
			}
			void CReader::ReadCell(CCellXLSB& oCell)
			{
				m_bCellPending = false;
				for (CAttribute& oAttribute : m_oTag.arAttributes)
				{
					const char* sName = AttributeName(oAttribute);
					oCell.ReadAttribute(sName, AttributeValue(oAttribute));
				}
				if (m_oTag.bEmpty)
					return;
				while (m_p < m_pEnd)
				{
					SkipText();
					if (m_p >= m_pEnd)
						return;
					if (m_pEnd - m_p >= 2 && m_p[1] == '/')
					{
						SkipEndTag();   // </c>
						return;
					}
					ParseStartTag();
					if (IsTag("v", 1))
						ReadValue(oCell.m_oValue, oCell.m_oType.GetValue());
					else if (IsTag("f", 1))
						ReadFormula(oCell.m_oFormula);
					else if (!m_oTag.bEmpty)
						SkipElement();
				}
			}
			void CReader::ReadValue(CTextXLSB& oValue, int eCellType)
			{
				const SimpleTypes::Spreadsheet::ECellTypeType eType = (SimpleTypes::Spreadsheet::ECellTypeType)eCellType;
				for (CAttribute& oAttribute : m_oTag.arAttributes)
				{
					const char* sName = AttributeName(oAttribute);
					if (oValue.ReadAttribute(sName, AttributeValue(oAttribute)))
						break;
				}
				if (m_oTag.bEmpty)
				{
					oValue.fromEmptyElement(eType);
					return;
				}
				size_t nLen = 0;
				const char* pText = ReadElementText(nLen);
				oValue.fromText(pText, nLen, eType);
			}
			void CReader::ReadFormula(CFormulaXLSB& oFormula)
			{
				oFormula.m_bIsInit = true;
				for (CAttribute& oAttribute : m_oTag.arAttributes)
				{
					const char* sName = AttributeName(oAttribute);
					oFormula.ReadAttribute(sName, AttributeValue(oAttribute));
				}
				if (m_oTag.bEmpty)
					return;
				size_t nLen;
				const char* pText = ReadElementText(nLen);
				oFormula.m_oFormula.fromText(pText, nLen, false);
			}
			void CReader::FinishCell()
			{
				if (!m_bCellPending)
					return;
				m_bCellPending = false;
				if (!m_oTag.bEmpty)
					SkipElement();
			}
			void CReader::FinishRow()
			{
				while (m_bInRow && NextCell())
					FinishCell();
				m_bCellPending = false;
			}
		}
	}
}
