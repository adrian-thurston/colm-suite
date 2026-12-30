import 'a';
import a1 from 'a';
import * as b1 from 'b';
import { c1, d as d1, default as e1, 'f g' as f1, } from 'c';
import g1, { h1 } from 'd';
import i1, * as j1 from 'e';
import { } from 'f';
import k1 from 'g' with { type: 'json', 'a': 'b', };
import from from 'h'
import { as as as1, from as of } from 'i'

export * from 'a';
export * as l from 'b';
export * as 'm n' from 'b';
export { a1, b1 as o, c1 as 'p q', };
export { r, default as s, 't' as u, 'v' } from 'c';
export { };
export var w;
export let x = 1, { y } = 2;
export const z = a => { }
export function a2() { }
export async function* b2() { }
export class c2 { }

// A line that starts with a / goes on with an expression, but not with a
// function.
export default function () { }
/a/;

// These aren't import declarations.
import('a');
import.meta;
await import('b');

// A module can end in an export with no semicolon.
export const d2 = 1
