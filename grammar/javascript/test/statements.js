#!/usr/bin/env node
'use strict';
;
{ }
{ a; { b; } }

// An else belongs to the nearest if.
if (a) b;
if (a) b; else c;
if (a) { b; } else if (c) { d; } else { e; }
if (a) if (b) c; else d;
if (a) if (b) c; else d; else e;
if (a) { if (b) c; } else d;
if (a) while (b) if (c) d; else e;
if (a) for (;;) if (b) c; else d; else e;
if (a) f: if (b) c; else d;

for (;;) { }
for (a; b; c) d;
for (a = 0, b = 1; a < b; a++, b--) c;
for (var i = 0, j; i < 1; i++);
for (let i = ('a' in b) ? 1 : 2; ; );
for (const a in b) c;
for (a of [b, c]) d;
for (const a of b) for (const c of d) e;
for (let of of of);
for (async of => { }; ; ) break;
for await (const a of b) c;

while (a) b;
do { a; } while (b);
do a; while (b); c;
a: b: for (;;) { continue a; break b; break; continue; }
switch (a) { }
switch (a) { case 1: case 2: b; break; default: c; case d, e: { } }
try { a; } catch { b; }
try { a; } catch (b) { c; }
try { a; } catch ({ b, c: [d] }) { } finally { e; }
try { a; } finally { b; }
throw new a(b);
debugger;

// The declarations of things to dispose of.
{ using k = a, l = b; await using m = c; }
for (using n of a);
for (await using o of a);
using;
using(a);
using[a];

// Names and what looks like a declaration.
let
p = 1;
yes: 1;
({ }), function () { }, class { };
