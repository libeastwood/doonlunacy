"use strict";
const paks = document.getElementById("paks");
const start = document.getElementById("start");
const status = document.getElementById("status");
const canvas = document.getElementById("canvas");
let runtime;
let started = false;
const stage = document.getElementById("stage");
const changeView = document.getElementById("change-view");
let godotFrame, showingGodot = false;

function createGodotView() {
    if (godotFrame) return;
    godotFrame = document.createElement("iframe");
    godotFrame.id = "godot-view";
    godotFrame.title = "3D battlefield";
    godotFrame.tabIndex = -1;
    godotFrame.src = "godot/index.html?control-native-sdl=1";
    stage.appendChild(godotFrame);
    requestAnimationFrame(updateView);
}
function updateView() {
    const state = JSON.parse(DoonNativeObserver.controlState());
    changeView.disabled = !state.available && !state.requested && !state.owner;
    changeView.textContent = state.requested || state.owner ? "Return to SDL" : "Switch to 3D";
    if (state.owner !== showingGodot) {
        showingGodot = state.owner;
        stage.classList.toggle("godot", showingGodot);
        if (showingGodot) godotFrame.focus();
        else canvas.focus();
    }
    requestAnimationFrame(updateView);
}
changeView.addEventListener("click", () => {
    const state = JSON.parse(DoonNativeObserver.controlState());
    if (state.requested || state.owner) DoonNativeObserver.requestSDL();
    else DoonNativeObserver.requestHostGodot();
});

function validate(files) {
    const names = new Set();
    let bytes = 0;
    for (const file of files) {
        const name = file.name.toUpperCase();
        if (!/^[A-Z0-9_]{1,32}\.PAK$/.test(name) || names.has(name))
            throw new Error("Invalid or duplicate game-data filename: " + file.name);
        names.add(name);
        bytes += file.size;
        if (bytes > 256 * 1024 * 1024)
            throw new Error("Game data exceeds the 256 MiB import limit.");
    }
    if (!names.has("DUNE.PAK")) throw new Error("DUNE.PAK is required.");
    return names;
}

function createRuntime() {
    if (!globalThis.crossOriginIsolated || typeof SharedArrayBuffer !== "function")
        return Promise.reject(new Error("This threaded WebAssembly build requires cross-origin isolation and SharedArrayBuffer support."));
    return createDoonLunacy({
        canvas, noInitialRun: true,
        print: line => { console.log(line); if (line.includes("DOON_NATIVE_WASM_PROBE_OK")) status.textContent = line; },
        printErr: line => console.error(line),
        onAbort: message => { status.textContent = "Native client stopped: " + message; }
    });
}

async function initPersistentConfig() {
    const fs = runtime.FS;
    fs.mkdirTree("/doon-config");
    fs.mount(fs.filesystems.IDBFS, {}, "/doon-config");
    const sync = populate => new Promise((resolve, reject) =>
        fs.syncfs(populate, error => error ? reject(error) : resolve(true)));
    await sync(true);
    let tail = Promise.resolve();
    globalThis.DoonPersistCheckpoint = () => {
        const operation = tail.then(() => sync(false));
        tail = operation.catch(() => {});
        return operation;
    };
}
// Read just the PAK directory in the browser. The native game loads the actual INI.
function campaigns(buffer, fileSize) {
    const data = new DataView(buffer);
    const codes = new Set();
    const ascii = new TextDecoder("ascii");
    let limit = data.byteLength;
    for (let at = 0; at + 4 <= limit;) {
        const pos = data.getUint32(at, true);
        if (!pos) return Array.from(codes).sort();
        if (pos >= fileSize) break;
        limit = Math.min(limit, pos);
        at += 4;
        const start = at;
        while (at < limit && data.getUint8(at)) ++at;
        if (at + 5 > limit || at - start > 32) break;
        const name = ascii.decode(new Uint8Array(buffer, start, at - start)).toUpperCase();
        const next = data.getUint32(++at, true) || fileSize;
        if (next <= pos || next > fileSize) break;
        const match = /^SCEN([AHO]0(?:0[1-9]|1[0-9]|2[0-2]))\.INI$/.exec(name);
        if (match) codes.add(match[1]);
    }
    throw new Error("Invalid SCENARIO.PAK directory");
}
const campaign = document.getElementById("campaign");
let selection = 0;
paks.addEventListener("change", async () => {
    if (started) return;
    const revision = ++selection;
    start.disabled = campaign.disabled = true;
    campaign.replaceChildren(new Option("Main menu", ""));
    try {
        validate(paks.files);
        const archive = [...paks.files].find(f => f.name.toUpperCase() === "SCENARIO.PAK");
        if (archive) {
            const buffer = await archive.slice(0, 65536).arrayBuffer();
            if (revision !== selection) return;
            const names = {A:"Atreides", H:"Harkonnen", O:"Ordos"};
            const starts = [1,2,5,8,11,14,17,20,22];
            for (const code of campaigns(buffer, archive.size)) {
                const mission = starts.filter(n => n <= Number(code.slice(1))).length;
                campaign.add(new Option(names[code[0]] + " · Mission " + mission + " (" + code + ")", code));
            }
            campaign.disabled = campaign.length === 1;
        }
        start.disabled = false;
        status.textContent = "Ready to start.";
    } catch (error) {
        if (revision === selection) status.textContent = error.message;
    }
});
start.addEventListener("click", async () => {
    if (started) return;
    const files = [...paks.files];
    started = true;
    start.disabled = true;
    const code = campaign.value;
    campaign.disabled = paks.disabled = true;
    try {
        validate(files);
        status.textContent = "Loading native WebAssembly client…";
        runtime = await createRuntime();
        await initPersistentConfig();
        runtime.FS.mkdirTree("/DUNE2");
        for (const file of files)
            runtime.FS.writeFile("/DUNE2/" + file.name.toUpperCase(), new Uint8Array(await file.arrayBuffer()));
        status.textContent = "Starting native client.";
        createGodotView();
        canvas.focus();
        const result = runtime.callMain(code ? ["--campaign", code] : []);
        if (typeof result === "number" && result !== 0)
            throw new Error("Native client returned " + result);
    } catch (error) {
        status.textContent = "Could not start native client: " + error.message + ". Reload to retry.";
    }
});

// CI entry point is enabled only on an explicit test URL and does not start
// a substitute game. It calls main() in the real production binary.
if (new URLSearchParams(location.search).get("probe") === "1") {
    window.runNativeProbe = async () => {
        runtime = await createRuntime();
        await initPersistentConfig();
        runtime.callMain(["--wasm-probe"]);
    };
}
