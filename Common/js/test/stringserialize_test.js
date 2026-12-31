#!/usr/bin/env node
// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only
//
// Checks AscCommon.Hex.encode in Common/js/stringserialize.js, which the wasm
// hash worker (DesktopEditor/xmlsec/src/wasm/hash) embeds.
//
// Usage: node Common/js/test/stringserialize_test.js

"use strict";

const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const source = path.join(__dirname, "..", "stringserialize.js");

function load() {
	const context = vm.createContext({});
	vm.runInContext("window = self = globalThis;", context);
	vm.runInContext(fs.readFileSync(source, "utf8"), context, { filename: source });
	return context;
}

test("hexadecimal encoding preserves all byte values and case", () => {
	const context = load();
	const encode = context.AscCommon.Hex.encode;
	const bytes = Uint8Array.from({ length: 256 }, (_, value) => value);

	for (const input of [bytes, Array.from(bytes), bytes.subarray(15, 33)]) {
		const lower = Buffer.from(input).toString("hex");
		assert.equal(encode(input), lower);
		assert.equal(encode(input, false), lower);
		assert.equal(encode(input, true), lower.toUpperCase());
	}
	assert.equal(encode([0, 1, 15, 16, 255]), "00010f10ff");
	assert.equal(encode(new Uint8Array()), "");
	assert.equal(encode([], true), "");
	assert.equal(context.AscCommon.Hex["encode"], encode);
});

test("truthy case flags and out-of-range bytes keep current behavior", () => {
	const encode = load().AscCommon.Hex.encode;

	assert.equal(encode([255], 1), "FF");
	assert.equal(encode([255], "upper"), "FF");
	assert.equal(encode([255], 0), "ff");
	assert.equal(encode([255], ""), "ff");
	assert.equal(encode([256, -1, 1.5, 0]), "undefinedundefinedundefined00");
});

test("repeated encoding reuses byte representations", () => {
	const context = load();
	vm.runInContext(`
		globalThis.radixConversions = 0;
		const originalToString = Number.prototype.toString;
		Number.prototype.toString = function(radix) {
			if (radix === 16) ++globalThis.radixConversions;
			return originalToString.call(this, radix);
		};
	`, context);

	for (let index = 0; index < 100; index++) {
		assert.equal(context.AscCommon.Hex.encode([0, 15, 16, 255]), "000f10ff");
		assert.equal(context.AscCommon.Hex.encode([0, 15, 16, 255], true), "000F10FF");
	}
	assert.equal(context.radixConversions, 0,
		"encoding must not rebuild numeric byte-to-hex representations");
});
