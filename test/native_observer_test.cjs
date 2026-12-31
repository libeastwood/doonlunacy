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
