/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#include "filled_heap.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <new>

namespace
{
	// The fill byte, or -1 while no FilledHeap lives.
	std::atomic<int> g_fillByte{-1};
	std::atomic<unsigned> g_filledBlocks{0};
}

namespace test_heap
{
	FilledHeap::FilledHeap(unsigned char byte)
	{
		g_fillByte = byte;
	}

	FilledHeap::~FilledHeap()
	{
		g_fillByte = -1;
	}

	unsigned FilledBlocks()
	{
		return g_filledBlocks;
	}

	void ResetFilledBlocks()
	{
		g_filledBlocks = 0;
	}
}

// The array and nothrow forms call this one. operator delete is replaced as well, so that memory from malloc() is
// always released with free().
void* operator new(std::size_t size)
{
	void* block = std::malloc(size ? size : 1);
	if (!block)
		throw std::bad_alloc();
	const int fill = g_fillByte;
	if (fill >= 0)
	{
		std::memset(block, fill, size);
		++g_filledBlocks;
	}
	return block;
}

void operator delete(void* block) noexcept
{
	std::free(block);
}

void operator delete(void* block, std::size_t) noexcept
{
	std::free(block);
}
