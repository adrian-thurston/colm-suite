class A { }
class B extends A { }
class C extends (a, b) { }
class D extends a.b(c) { }
a = class { };
a = class E extends F { };

class G extends A {
	constructor(a) { super(a); super.b(); super[c] = new.target; }
	d() { }
	'e'() { }
	1() { }
	[f]() { }
	#g() { }
	get h() { return this.#g; }
	set h(i) { this?.#g; }
	async j() { }
	*k() { }
	async *l() { }
	static m() { }
	static async *n() { }
	static get o() { }
	;
	p;
	q = 1;
	#r = this.q;
	's' = 2; [t] = 3; 4 = 5;
	static u = 1;
	static #v;
	static { this.#v = 1; }
	w() { return #r in this && !(#r in a); }
}

// Members with the names of modifiers.
class H {
	get; set; static; async;
	get = 1; static static; static async = 2;
	get() { } set() { } static() { } async() { }
	static get() { } static static() { }
	get get() { } set set(a) { } async async() { }
	if() { } get class() { }
}
