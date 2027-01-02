"use strict";
const assert = require("node:assert/strict");
require("../web/native_observer.js");
const b = globalThis.DoonNativeObserver;
assert.equal(b.mode(), 0);
assert.equal(b.publish("{}"), false);
let previous = 0;
for (let i = 0; i < 100; i++) {
    const current = b.attach();
    assert.notEqual(current, previous);
    assert.equal(b.mode(), 1);
    assert.equal(b.take(previous), "");
    assert.equal(b.publish('{"map":["0"],"objects":[]}'), true);
    assert.equal(b.mode(), 0); // no overwrite of unconsumed atlas
    assert.equal(b.publish("{}"), false);
    assert.equal(b.take(previous), "");
    assert.deepEqual(JSON.parse(b.take(current)), {map:["0"],objects:[]});
    assert.equal(b.mode(), 2);
    assert.equal(b.publish('{"tiles":[],"objects":[]}'), true);
    b.reset(previous);
    assert.equal(b.mode(), 0); // stale observer cannot reset active one
    assert.equal(b.take(current), '{"tiles":[],"objects":[]}');
    b.reset(current);
    assert.equal(b.mode(), 1);
    b.detach(previous);
    assert.equal(b.mode(), 1);
    b.detach(current);
    assert.equal(b.mode(), 0);
    previous = current;
}
console.log("Native observer mailbox: 100 attach/reset/detach cycles passed");

for (let i = 0; i < 100; i++) {
    const t = b.attach();
    b.nativeAvailable(true);
    assert.equal(b.requestGodot(t), false); // no full snapshot ack
    assert.equal(b.publish('{"map":["0"],"objects":[]}'), true);
    b.take(t);
    assert.equal(b.ack(t), true);
    b.nativeAvailable(true);
    assert.equal(b.requestGodot(t), true);
    assert.equal(b.owns(t), false); // pending until native frame
    assert.equal(b.submit(t, "move 1 2 3"), 0);
    assert.equal(b.nativeBegin(true), true);
    assert.equal(b.owns(t), true);
    assert.equal(b.submit(t - 1, "move 1 2 3"), 0);
    const id = b.submit(t, "move 1 2 3");
    assert.ok(id > 0);
    assert.equal(b.submit(t, "move 1 2 3\nstop 1"), 0);
    b.requestSDL();
    assert.equal(b.submit(t, "stop 1"), 0);
    assert.equal(b.nativeBegin(true), true); // drain before return
    assert.equal(b.nativeTake(), "move 1 2 3");
    assert.equal(b.nativeTake(), "");
    b.nativeResult(true);
    assert.deepEqual(JSON.parse(b.result(t)), {id,accepted:true});
    assert.deepEqual(JSON.parse(b.takeResult(t)), {id,accepted:true});
    assert.equal(b.takeResult(t), "");
    assert.equal(b.nativeBegin(true), false);
    assert.equal(b.nativeTake(), "");
    assert.equal(b.requestGodot(t), true);
    assert.equal(b.nativeBegin(true), true);
    assert.ok(b.submit(t, "stop 2") > 0);
    b.nativeInvalidate(); // map or state transition revokes stale orders
    assert.equal(b.owns(t), false);
    assert.equal(b.nativeTake(), "");
    assert.equal(b.requestGodot(t), false);
    assert.equal(b.mode(), 1);
    b.detach(t);
}
console.log("Native control lease: 100 frame-owned transfers with orderly drain, stale-token rejection and reset passed");

const session = b.attach();
b.publish('{"map":["0"],"objects":[]}');
b.take(session); b.ack(session); b.nativeAvailable(true);
assert.equal(b.requestGodot(session), true);
assert.equal(b.nativeBegin(true), true);
const queued = [];
for (let i = 0; i < 64; ++i) queued.push(b.submit(session, "stop " + i));
assert.ok(queued.every(id => id > 0));
assert.equal(b.submit(session, "stop 99"), 0);
for (let i = 0; i < queued.length; ++i) {
    assert.equal(b.nativeTake(), "stop " + i);
    b.nativeResult(i % 2 === 0);
}
for (let i = 0; i < queued.length; ++i)
    assert.deepEqual(JSON.parse(b.takeResult(session)), {id:queued[i], accepted:i%2===0});
assert.equal(b.nativeTake(), "");
assert.equal(b.takeResult(session), "");
b.detach(session);
console.log("Native order queue: 64 bounded commands, FIFO exact-once receipts passed");

const v = b.attach();
b.publish('{"map":["0"],"objects":[]}'); b.take(v); b.ack(v); b.nativeAvailable(true);
assert.equal(b.requestHostGodot(), true); b.nativeBegin(true);
assert.equal(b.submitView(v - 1, "1 2 0"), false);
assert.equal(b.submitView(v, "1 2 1 42"), true);
assert.equal(b.submitView(v, "2 3 2 42 43"), true);
assert.equal(b.submitView(v, "2 3 0\n"), false);
b.requestSDL();
assert.equal(b.submitView(v, "1 2 0"), false);
assert.equal(b.nativeBegin(true), true);
assert.equal(b.nativeTakeView(), "2 3 2 42 43");
assert.equal(b.nativeTakeView(), "");
assert.equal(b.nativeBegin(true), false);
b.detach(v);
console.log("Latest camera/selection mailbox drained before SDL reacquires input");

async function testPilotAndSave() {
    const t = b.attach();
    b.publish('{"map":["0"],"objects":[]}'); b.take(t); b.ack(t); b.nativeAvailable(true);
    const initialGeneration = b.verificationGeneration();
    assert.equal(b.requestHostGodot(), true); b.nativeBegin(true);
    assert.equal(b.verificationGeneration(), initialGeneration + 1);
    assert.equal(b.submitPilot(t-1, 500, 1, 1), false);
    assert.equal(b.submitPilot(t, 3143, 1, 1), false);
    assert.equal(b.submitPilot(t, 500, 2, 1), false);
    assert.equal(b.submitPilot(t, -500, -1, 1), true);
    assert.equal(b.nativePilot(), "-500 -1 1");
    await new Promise(resolve => setTimeout(resolve, 225));
    assert.equal(b.nativePilot(), "");
    assert.equal(b.submitPilot(t, 0, 1, 0), true);
    const g = b.verificationGeneration();
    b.ack(t, "deadbeef", g-1, true);
    assert.equal(b.verifiedState(), "");
    b.ack(t, "deadbeef", g, true);
    assert.deepEqual(JSON.parse(b.verifiedState()), {digest:"deadbeef", generation:g, paused:true, owner:true});
    for (const command of ["attack_ground 1 2 3", "move_group 1 2 3", "cancel_training 1"]) {
        const order = b.submit(t, command);
        assert.ok(order > 0);
        assert.equal(b.nativeTake(), command);
        b.nativeResult(true);
        assert.deepEqual(JSON.parse(b.takeResult(t)), {id:order, accepted:true});
    }
    const id = b.submit(t, "save_checkpoint");
    assert.ok(id > 0);
    assert.equal(b.nativeTake(), "save_checkpoint");
    let finish;
    globalThis.DoonPersistCheckpoint = () => new Promise(resolve => finish = resolve);
    b.nativeResult(true);
    b.requestSDL();
    assert.equal(b.nativePilot(), "");
    assert.equal(b.nativeBegin(true), true); // don't hand off before durable write receipt
    assert.equal(b.takeResult(t), "");
    await Promise.resolve(); finish(true);
    await new Promise(resolve => setImmediate(resolve));
    assert.deepEqual(JSON.parse(b.takeResult(t)), {id, accepted:true});
    assert.equal(b.nativeBegin(true), false);
    assert.equal(b.verifiedState(), "");
    assert.equal(b.requestHostGodot(), true); b.nativeBegin(true);
    const denied = b.submit(t, "save_checkpoint");
    assert.equal(b.nativeTake(), "save_checkpoint");
    globalThis.DoonPersistCheckpoint = () => Promise.reject(new Error("storage unavailable"));
    b.nativeResult(true);
    await new Promise(resolve => setImmediate(resolve));
    assert.deepEqual(JSON.parse(b.takeResult(t)), {id:denied, accepted:false});
    b.detach(t);
    delete globalThis.DoonPersistCheckpoint;
    console.log("Cockpit sample validation, expiry, generation freshness, durable checkpoint receipt and failure handling passed");
}
testPilotAndSave().catch(error => { console.error(error); process.exitCode = 1; });
