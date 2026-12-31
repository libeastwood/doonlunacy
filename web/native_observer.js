/* A single local-frame mailbox between the native WebAssembly module and
 * the existing Godot field. No simulation, storage, network or asset fetch. */
(function (root) {
    "use strict";
    let session = 0, active = false, full = true, pending = null;
    const bridge = Object.freeze({
        attach() {
            session += 1;
            active = true;
            full = true;
            pending = null;
            return session;
        },
        detach(token) {
            if (active && token === session) {
                active = false;
                pending = null;
                full = true;
            }
        },
        reset(token) {
            if (active && token === session) {
                pending = null;
                full = true;
            }
        },
        mode() { return active && pending === null ? (full ? 1 : 2) : 0; },
        publish(raw) {
            if (!active || pending !== null || typeof raw !== "string" ||
                raw.length === 0 || raw.length > 64 * 1024 * 1024) return false;
            pending = raw;
            full = false;
            return true;
        },
        take(token) {
            if (!active || token !== session || pending === null) return "";
            const value = pending;
            pending = null;
            return value;
        }
    });
    root.DoonNativeObserver = bridge;
})(globalThis);
