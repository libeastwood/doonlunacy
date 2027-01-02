"use strict";
// Optional real-play acceptance, NOT the asset-free CI probe. The operator
// supplies their own permitted PAKs and enters an actual battle in Chromium.
// No private game data is uploaded or included in a build artifact.
const {chromium} = require("playwright");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

(async () => {
    const dir = process.env.DOON_PAK_DIR;
    if (!dir) throw new Error("DOON_PAK_DIR must point to operator-supplied game data");
    const files = fs.readdirSync(dir).filter(f => /^[A-Z0-9_]{1,32}\.PAK$/i.test(f)).map(f => path.join(dir, f));
    assert.ok(files.some(f => path.basename(f).toUpperCase() === "DUNE.PAK"));
    const url = new URL(process.env.DOON_NATIVE_TEST_URL || "http://127.0.0.1:8765/index.html");
    if (!["127.0.0.1", "localhost", "[::1]"].includes(url.hostname))
        throw new Error("Acceptance requires a loopback server for private data");
    url.searchParams.set("verify", "1");
    const browser = await chromium.launch({headless:false, args:["--use-gl=angle","--use-angle=swiftshader"]});
    try {
        const page = await browser.newPage();
        const errors = [];
        page.on("pageerror", e => errors.push(String(e)));
        page.on("console", m => {
            if (m.type() === "error" && /SCRIPT ERROR|Parse Error|Failed to load script|abort\(/i.test(m.text()))
                errors.push(m.text());
        });
        await page.goto(url.href);
        await page.locator("#paks").setInputFiles(files);
        await page.locator("#start").click();
        console.log("Enter a real campaign or skirmish battle in SDL; no fixture is used.");
        const button = page.locator("#change-view");
        await page.waitForFunction(() => !document.querySelector("#change-view").disabled, undefined, {timeout:300000});
        await button.click();
        let state = await page.waitForFunction(() => {
            const raw = DoonNativeObserver.verifiedState();
            return raw && JSON.parse(raw).owner && document.querySelector("#stage").classList.contains("godot") && JSON.parse(raw);
        }, undefined, {timeout:60000}).then(h => h.jsonValue());
        if (!state.paused) {
            await page.frameLocator("#godot-view").locator("canvas").press("F6");
            state = await page.waitForFunction(() => {
                const raw = DoonNativeObserver.verifiedState();
                return raw && JSON.parse(raw).paused && JSON.parse(raw);
            }, undefined, {timeout:60000}).then(h => h.jsonValue());
        }
        const baseline = state.digest;
        let previous = state.generation;
        for (let i=0; i<200; ++i) {
            const wantGodot = i % 2 === 1;
            await button.click();
            state = await page.waitForFunction(({wantGodot, previous}) => {
                const raw = DoonNativeObserver.verifiedState();
                if (!raw) return false;
                const s = JSON.parse(raw);
                return s.generation > previous && s.owner === wantGodot &&
                    document.querySelector("#stage").classList.contains("godot") === wantGodot && s;
            }, {wantGodot, previous}, {timeout:60000}).then(h => h.jsonValue());
            assert.equal(state.paused, true);
            assert.equal(state.digest, baseline, "native state changed across paused handoff");
            previous = state.generation;
        }
        assert.deepEqual(errors, []);
        console.log("REAL SDL3/Godot: 100 round trips, 200 frame-acknowledged switches; native digest unchanged: " + baseline);
    } finally { await browser.close(); }
})().catch(e => { console.error(e); process.exitCode=1; });
