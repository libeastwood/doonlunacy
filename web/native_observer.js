/* One local mailbox and frame-boundary control lease. The native client
 * remains the only simulation clock and the only authority for orders. */
(function (root) {
    "use strict";
    let session = 0, active = false, full = true, pending = null;
    let deliveredFull = false, ready = false, available = false;
    let requested = false, owner = false, sequence = 0, inFlight = null;
    let queue = [], receipts = [], lastResult = null, view = null;
    const valid = token => active && token === session;
    function revoke() {
        requested = false;
        owner = false;
        available = false;
        queue = [];
        view = null;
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
        ack(token) {
            if (!valid(token) || !deliveredFull) return false;
            ready = true;
            return true;
        },
        // Requests are committed only when the native frame begins.
        requestGodot(token) {
            if (!valid(token) || !ready || !available) return false;
            requested = true;
            return true;
        },
        requestSDL() { requested = false; },
        requestHostGodot() { return bridge.requestGodot(session); },
        controlState() { return JSON.stringify({available, requested, owner}); },
        owns(token) { return valid(token) && owner; },
        nativeBegin(eligible) {
            if (!eligible || !active || !ready) { revoke(); return false; }
            available = true;
            // Drain previously submitted orders before a requested return.
            owner = requested || (owner && (queue.length > 0 || inFlight !== null || view !== null));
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
                typeof command !== "string" || !/^[a-z0-9 \t-]{1,1024}$/.test(command))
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
        nativeTake() {
            if (!owner || inFlight !== null || !queue.length) return "";
            inFlight = queue.shift();
            return inFlight.command;
        },
        nativeResult(accepted) {
            if (inFlight === null) return;
            lastResult = {id:inFlight.id, accepted:!!accepted};
            receipts.push(lastResult);
            inFlight = null;
        },
        result(token) { return valid(token) && lastResult ? JSON.stringify(lastResult) : ""; },
        takeResult(token) { return valid(token) && receipts.length ? JSON.stringify(receipts.shift()) : ""; }
    });
    root.DoonNativeObserver = bridge;
})(globalThis);
