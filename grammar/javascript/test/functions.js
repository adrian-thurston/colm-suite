function a() { }
function b(c, d = 1, { e, f: [g] }, ...h) { }
function i(j, k, ) { }
async function l() { await m; }
function* n() { yield; yield o; yield* p; q = yield r; s(yield, yield); }
async function* t() { yield await u; }
(function () { })();
(function v() { })();
!function () { }();
w = async function* () { };

// Arrows.
() => a;
a => b;
(a) => b;
(a, b) => c;
(a, b, ) => c;
(a = 1, { b, c: d = 2 }, [e, , f], ...g) => h;
({ a = 1 }) => a;
([a, b]) => { return a; };
async () => await a;
async a => a;
async (a, b) => { };
a => b => c => d;
a => ({ });
a => ({ b }).c;
a => { };
a => b, c;
a = b => c ? d : e;
f(a => b, (c) => d, async e => g);

// A ( that isn't the start of an arrow's parameters.
(a);
(a, b);
(a = 1);
({ a: 1 });
([a, b]);
async(a);
async(a, b);
async (a = 1);
a ? (b) : c => d;
a ? (b) => c : d;
a ? (b, c) => (d) : e;
a ? b => (c) : d => e;
