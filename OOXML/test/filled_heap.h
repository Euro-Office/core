/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The one replacement of the global operator new of this test program (filled_heap.cpp). A program may define it only
// once, so every test that needs new blocks filled with a known byte uses this helper instead of its own operator new.
//
// The converter library takes this operator new from the program where the executable's definition replaces the
// library's (ELF platforms, the library is linked dynamically); elsewhere only the program's own blocks are filled.

#pragma once

namespace test_heap
{
	// While an instance lives, every block from operator new is filled with the given byte, so a field that nothing
	// sets reads that byte instead of whatever the heap held before.
	class FilledHeap
	{
	public:
		explicit FilledHeap(unsigned char byte);
		~FilledHeap();
		FilledHeap(const FilledHeap&) = delete;
		FilledHeap& operator=(const FilledHeap&) = delete;
	};

	// The number of blocks filled since the last ResetFilledBlocks().
	unsigned FilledBlocks();
	void ResetFilledBlocks();
}
