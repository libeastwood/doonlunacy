/* One local mailbox and frame-boundary control lease. The native client
 * remains the only simulation clock and the only authority for orders. */
(function (root) {
    "use strict";
    let session = 0, active = false, full = true, pending = null;
    let deliveredFull = false, ready = false, available = false;
    let requested = false, owner = false, sequence = 0, inFlight = null;
    let queue = [], receipts = [], lastResult = null, view = null, pilot = null;
    let generation = 0, verified = null;
    const valid = token => active && token === session;
    function revoke() {
        requested = false;
        if (owner) generation += 1;
        owner = false;
        verified = null;
        available = false;
        queue = [];
        view = null;
        pilot = null;
        inFlight = null;
        lastResult = null;
        receipts = [];
    }
    function resetSnapshot() {
        revoke();
        full = true;
        pending = null;
        deliveredFull = false;
        ready = false;
    }
    const bridge = Object.freeze({
        attach() {
            session += 1;
            active = true;
            resetSnapshot();
            return session;
        },
        detach(token) {
            if (valid(token)) { active = false; resetSnapshot(); }
        },
        reset(token) { if (valid(token)) resetSnapshot(); },
        mode() { return active && pending === null ? (full ? 1 : 2) : 0; },
        publish(raw) {
            if (!active || pending !== null || typeof raw !== "string" ||
                raw.length === 0 || raw.length > 64 * 1024 * 1024) return false;
            pending = {raw, full};
            full = false;
            return true;
        },
        take(token) {
            if (!valid(token) || pending === null) return "";
            const value = pending;
            pending = null;
            deliveredFull ||= value.full;
            return value.raw;
        },
        ack(token, digest = "", snapshotGeneration = -1, paused = false) {
            if (!valid(token) || !deliveredFull) return false;
            ready = true;
            if (typeof digest === "string" && /^[0-9a-f]{1,16}$/.test(digest) && snapshotGeneration === generation)
                verified = {digest, generation, paused:!!paused, owner};
            return true;
        },
        // Requests are committed only when the native frame begins.
        requestGodot(token) {
            if (!valid(token) || !ready || !available) return false;
            requested = true;
            return true;
        },
        requestSDL() { requested = false; pilot = null; },
        requestHostGodot() { return bridge.requestGodot(session); },
        controlState() { return JSON.stringify({available, requested, owner}); },
        verificationGeneration() { return generation; },
        verifiedState() { return verified ? JSON.stringify(verified) : ""; },
        owns(token) { return valid(token) && owner; },
        nativeBegin(eligible) {
            if (!eligible || !active || !ready) { revoke(); return false; }
            available = true;
            // Drain previously submitted orders before a requested return.
            const next = requested || (owner && (queue.length > 0 || inFlight !== null || view !== null));
            if (next !== owner) { generation += 1; verified = null; }
            owner = next;
            return owner;
        },
        nativeAvailable(eligible) {
            if (!eligible) revoke();
            else available = active && ready;
        },
        nativeInvalidate() { resetSnapshot(); },
        submit(token, command) {
            if (!valid(token) || !owner || !requested || queue.length >= 64 ||
                queue.length + receipts.length + Number(inFlight !== null) >= 128 ||
                typeof command !== "string" || !/^[a-z0-9_ \t-]{1,1024}$/.test(command))
                return 0;
            const id = ++sequence;
            queue.push({id, command});
            return id;
        },
        submitView(token, raw) {
            if (!valid(token) || !owner || !requested || typeof raw !== "string" ||
                !/^[0-9 ]{1,1024}$/.test(raw)) return false;
            view = raw;
            return true;
        },
        nativeTakeView() {
            if (!owner || view === null) return "";
            const raw = view;
            view = null;
            return raw;
        },
        submitPilot(token, heading, throttle, trigger) {
            if (!valid(token) || !owner || !requested ||
                !Number.isInteger(heading) || heading < -3142 || heading > 3142 ||
                !Number.isInteger(throttle) || throttle < -1 || throttle > 1 ||
                ![0,1].includes(trigger)) return false;
            pilot = {raw: heading + " " + throttle + " " + trigger, at: performance.now()};
            return true;
        },
        nativePilot() {
            return owner && requested && pilot && performance.now() - pilot.at <= 200 ? pilot.raw : "";
        },
        nativeTake() {
            if (!owner || inFlight !== null || !queue.length) return "";
            inFlight = queue.shift();
            return inFlight.command;
        },
        nativeResult(accepted) {
            if (inFlight === null) return;
            const item = inFlight;
            const complete = ok => {
                if (inFlight !== item) return;
                lastResult = {id:item.id, accepted:!!ok};
                receipts.push(lastResult);
                inFlight = null;
            };
            if (accepted && item.command === "save_checkpoint") {
                // A write to MEMFS alone is not a durable checkpoint.
                const timeout = setTimeout(() => complete(false), 10000);
                Promise.resolve().then(() => root.DoonPersistCheckpoint?.()).then(
                    ok => { clearTimeout(timeout); complete(ok === true); },
                    () => { clearTimeout(timeout); complete(false); });
            } else complete(accepted);
        },
        result(token) { return valid(token) && lastResult ? JSON.stringify(lastResult) : ""; },
        takeResult(token) { return valid(token) && receipts.length ? JSON.stringify(receipts.shift()) : ""; }
    });
    root.DoonNativeObserver = bridge;
})(globalThis);
