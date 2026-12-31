"use strict";
const { chromium } = require("playwright");
const assert = require("node:assert/strict");

(async () => {
    const browser = await chromium.launch({headless:true, args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try {
        const page = await browser.newPage();
        page.setDefaultTimeout(60000);
        const errors = [];
        page.on("pageerror", error => errors.push(String(error)));
        await page.goto("http://127.0.0.1:8765/index.html?probe=1");
        assert.equal(await page.evaluate(() => crossOriginIsolated), true);
        await page.evaluate(() => window.runNativeProbe());
        await page.waitForFunction(() => document.getElementById("status").textContent.includes("DOON_NATIVE_WASM_PROBE_OK"), undefined, {timeout: 60000});
        // Test actual IDBFS persistence rather than an in-memory mock.
        assert.equal(await page.evaluate(async () => {
            runtime.FS.writeFile("/doon-config/.ci-probe", "checkpoint-persistence");
            return await DoonPersistCheckpoint();
        }), true);
        await page.reload();
        await page.evaluate(() => window.runNativeProbe());
        await page.waitForFunction(() => document.getElementById("status").textContent.includes("DOON_NATIVE_WASM_PROBE_OK"));
        assert.equal(await page.evaluate(() => runtime.FS.readFile("/doon-config/.ci-probe", {encoding:"utf8"})), "checkpoint-persistence");
        assert.equal(await page.evaluate(async () => {
            runtime.FS.unlink("/doon-config/.ci-probe");
            return await DoonPersistCheckpoint();
        }), true);
        // Boot the actual exported Godot field in the same host, not a substitute game.
        const wasm = page.waitForResponse(r => r.url().endsWith('/godot/index.wasm') && r.ok(), {timeout:120000});
        const pack = page.waitForResponse(r => r.url().endsWith('/godot/index.pck') && r.ok(), {timeout:120000});
        page.on("console", message => {
            if (message.type() === "error" && /SCRIPT ERROR|Parse Error|Failed to load script/i.test(message.text()))
                errors.push(message.text());
        });
        await page.evaluate(() => createGodotView());
        await Promise.all([wasm, pack]);
        await page.waitForFunction(() => DoonNativeObserver.mode() === 1, undefined, {timeout:120000});
        const state = await page.evaluate(() => JSON.parse(DoonNativeObserver.controlState()));
        assert.equal(state.owner, false);
        assert.equal(state.available, false);
        assert.equal(await page.locator("#change-view").isDisabled(), true);
        assert.deepEqual(errors, []);
        console.log("Actual Godot Web field attached to native host; control correctly remains unavailable without a battle snapshot.");
        console.log("Production SDL3 WebAssembly executable: native CPython, Boost, game scripts and SDL window verified.");
    } finally { await browser.close(); }
})().catch(error => { console.error(error); process.exitCode = 1; });
