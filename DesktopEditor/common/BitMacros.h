// SPDX-FileCopyrightText: 2010-2023 Ascensio System SIA
// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// SPDX-FileCopyrightText: Euro-Office contributors
// Modified by Euro-Office contributors, see MODIFICATIONS.txt

// Bit-field helpers shared by the binary format readers/writers (DOC, XLS, XLSB, PPT, RTF).
// These used to be copied into several headers; keep this the only definition.
// Every argument is parenthesized, so expressions can be passed safely.
#pragma once

// Value of bit `num` of `from`, as bool.
#define GETBIT(from, num) (((from) & (1 << (num))) != 0)

// Bits `numL`..`numH` (inclusive) of `from`, shifted down to bit 0.
#define GETBITS(from, numL, numH) (((from) & (((1 << ((numH) - (numL) + 1)) - 1) << (numL))) >> (numL))

// Set (setorclear true) or clear (false) bit `num` of `to`.
#define SETBIT(to, num, setorclear) {(setorclear) ? ((to) |= (1 << (num))) : ((to) &= ~(1 << (num)));}

// Store `val` into bits `numL`..`numH` (inclusive) of `to`.
#define SETBITS(to, numL, numH, val) {(to) &= ~(((1 << ((numH) - (numL) + 1)) - 1) << (numL)); (to) |= (((val) & ((1 << ((numH) - (numL) + 1)) - 1)) << (numL));}
