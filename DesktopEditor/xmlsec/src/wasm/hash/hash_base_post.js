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

    
    var HashAlgs = {
        MD2       : 0,
        MD4       : 1,
        MD5       : 2,
        RMD160    : 3,
        SHA1      : 4,
        SHA256    : 5,
        SHA384    : 6,
        SHA512    : 7,
        WHIRLPOOL : 8
    };

    var HashSizes = [
        16,
        16,
        16,
        20,
        20,
        32,
        48,
        64,
        64
    ];

	window["AscCommon"] = window.AscCommon = (window["AscCommon"] || {});
	window.AscCommon["Hash"] = window.AscCommon.Hash = {};
	window.AscCommon.Hash["HashAlgs"] = window.AscCommon.Hash.HashAlgs = HashAlgs;
	window.AscCommon.Hash["HashSizes"] = window.AscCommon.Hash.HashSizes = HashSizes;
	
	function HashObj() { this.buf; }
	HashObj.prototype["buffer"] = HashObj.prototype.buffer = function()	{ return this.buf; };
	HashObj.prototype["base64"] = HashObj.prototype.base64 = function() { return window.AscCommon.Base64.encode(this.buf); };
	HashObj.prototype["hex"] = HashObj.prototype.hex = function() { return window.AscCommon.Hex.encode(this.buf); };
	
	window.AscCommon.Hash["hash"] = window.AscCommon.Hash.hash = function(data, alg)
	{
		if (typeof alg === "string")
		{
			switch (alg)
			{
				case "md2" : alg = HashAlgs.MD2; break;
				case "md4" : alg = HashAlgs.MD4; break;
				case "md5" : alg = HashAlgs.MD5; break;
				case "rmd160" : alg = HashAlgs.RMD160; break;
				case "sha1" : alg = HashAlgs.SHA1; break;
				case "sha256" : alg = HashAlgs.SHA256; break;
				case "sha384" : alg = HashAlgs.SHA384; break;
				case "sha512" : alg = HashAlgs.SHA512; break;
				case "whirlpool" : alg = HashAlgs.WHIRLPOOL; break;
				default:
					alg = HashAlgs.SHA256;
			}
		}
		
		var arrayData = null;
		if (typeof data === "string")
			arrayData = data.toUtf8(true);
		else
			arrayData = data;
		
        var dataPointer = Module["_malloc"](arrayData.length);
        Module["HEAPU8"].set(arrayData, dataPointer);		
		var resultPointer = Module["_hash"](dataPointer, arrayData.length, alg);
		Module["_free"](dataPointer);
		
		var result = new HashObj();
		if (0 != resultPointer)
		{
			var tmp = new Uint8Array(Module["HEAPU8"].buffer, resultPointer, HashSizes[alg]);
			result.buf = new Uint8Array(tmp.length);
			result.buf.set(tmp, 0);
			Module["_free"](resultPointer);
		}
		else
		{
			result.buf = [];
		}
		
		return result;
	};
	
	window.AscCommon.Hash["hashOffice"] = window.AscCommon.Hash.hash = function(password, salt, spinCount, alg)
	{
		if (typeof alg === "string")
		{
			switch (alg)
			{
				case "md2" : alg = HashAlgs.MD2; break;
				case "md4" : alg = HashAlgs.MD4; break;
				case "md5" : alg = HashAlgs.MD5; break;
				case "rmd160" : alg = HashAlgs.RMD160; break;
				case "sha1" : alg = HashAlgs.SHA1; break;
				case "sha256" : alg = HashAlgs.SHA256; break;
				case "sha384" : alg = HashAlgs.SHA384; break;
				case "sha512" : alg = HashAlgs.SHA512; break;
				case "whirlpool" : alg = HashAlgs.WHIRLPOOL; break;
				default:
					alg = HashAlgs.SHA256;
			}
		}

		var passwordData = password.toUtf8();
		var passwordPointer = Module["_malloc"](passwordData.length);
		Module["HEAPU8"].set(passwordData, passwordPointer);

		var saltData = salt.toUtf8();
		var saltPointer = Module["_malloc"](saltData.length);
		Module["HEAPU8"].set(saltData, saltPointer);

		var resultPointer = Module["_hash2"](passwordPointer, saltPointer, spinCount, alg);

		Module["_free"](passwordPointer);
		Module["_free"](saltPointer);

		var result = new HashObj();
		if (0 != resultPointer)
		{
			var tmp = new Uint8Array(Module["HEAPU8"].buffer, resultPointer, HashSizes[alg]);
			result.buf = new Uint8Array(tmp.length);
			result.buf.set(tmp, 0);
			Module["_free"](resultPointer);
		}
		else
		{
			result.buf = [];
		}

		return result;
	};

    Module.onRuntimeInitialized = function () {
        self.onEngineInit();
    };

})(self, undefined);
