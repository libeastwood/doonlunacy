"use strict";
const { chromium } = require("playwright");
const assert = require("node:assert/strict");

(async () => {
    const browser = await chromium.launch({headless:true});
    try {
        const page = await browser.newPage();
        page.setDefaultTimeout(60000);
        const errors = [];
        page.on("pageerror", error => errors.push(String(error)));
        await page.goto("http://127.0.0.1:8765/index.html?probe=1");
        assert.equal(await page.evaluate(() => crossOriginIsolated), true);
        await page.evaluate(() => window.runNativeProbe());
        await page.waitForFunction(() => document.getElementById("status").textContent.includes("DOON_NATIVE_WASM_PROBE_OK"), undefined, {timeout: 60000});
        assert.deepEqual(errors, []);
        console.log("Production SDL3 WebAssembly executable: native CPython, Boost, game scripts and SDL window verified.");
    } finally { await browser.close(); }
})().catch(error => { console.error(error); process.exitCode = 1; });
