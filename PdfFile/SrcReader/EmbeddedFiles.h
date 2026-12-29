/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#ifndef _PDF_READER_EMBEDDED_FILES_H
#define _PDF_READER_EMBEDDED_FILES_H

#include "../lib/xpdf/Object.h"
#include "../lib/xpdf/Array.h"
#include "../lib/xpdf/Dict.h"

namespace PdfReader
{
	// Calls fEntry(Object* pName, Object* pFileSpec, Object* pFileSpecNF) for each entry of the name tree of
	// the embedded files. pFileSpecNF is the reference, if the file specification is an object of its own.
	template <class TEntry>
	void ForEachEmbeddedFile(Object* pNode, const TEntry& fEntry, int nDepth = 0)
	{
		// a damaged document can have a loop in the tree
		if (!pNode->isDict() || nDepth > 32)
			return;

		Object oKids, oNames;
		if (pNode->dictLookup("Kids", &oKids)->isArray())
		{
			for (int i = 0; i < oKids.arrayGetLength(); ++i)
			{
				Object oKid;
				oKids.arrayGet(i, &oKid);
				ForEachEmbeddedFile(&oKid, fEntry, nDepth + 1);
				oKid.free();
			}
		}
		else if (pNode->dictLookup("Names", &oNames)->isArray())
		{
			for (int i = 0; i + 1 < oNames.arrayGetLength(); i += 2)
			{
				Object oName, oSpec, oSpecNF;
				oNames.arrayGet(i, &oName);
				oNames.arrayGet(i + 1, &oSpec);
				oNames.arrayGetNF(i + 1, &oSpecNF);
				fEntry(&oName, &oSpec, &oSpecNF);
				oName.free(); oSpec.free(); oSpecNF.free();
			}
		}
		oKids.free(); oNames.free();
	}

	// Number of the object with the content, 0 if there is none
	inline int GetEmbeddedFileRef(Object* pFileSpec)
	{
		int nRes = 0;
		Object oEF, oRef;
		if (pFileSpec->isDict() && pFileSpec->dictLookup("EF", &oEF)->isDict() && oEF.dictLookupNF("F", &oRef)->isRef())
			nRes = oRef.getRefNum();
		oRef.free(); oEF.free();
		return nRes;
	}

	// The root of the name tree of the embedded files, free it after use
	inline Object* GetEmbeddedFilesTree(XRef* xref, Object* pRes)
	{
		Object oCatalog, oNames;
		if (xref->getCatalog(&oCatalog)->isDict() && oCatalog.dictLookup("Names", &oNames)->isDict())
			oNames.dictLookup("EmbeddedFiles", pRes);
		else
			pRes->initNull();
		oNames.free(); oCatalog.free();
		return pRes;
	}
}

#endif // _PDF_READER_EMBEDDED_FILES_H
