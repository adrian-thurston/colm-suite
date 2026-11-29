/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * Lifetime: no struct is lost or freed twice, and each is freed as soon as its
 * last strong reference goes (struct-lifetime-requirements.md's Validation).
 * Every case that ends ok ends with model_free()'s leak check.
 */

#include <stdlib.h>

#include "test.h"

/* s { N: int } */
static const struct mtype t_s;
static const struct slot s_slots[] = { { "N", &t_int, 0 } };
static const struct mtype t_s = { K_STRUCT, "s", 1, s_slots, 0, 0, 0 };

/* holder { S: s, W: weak<s> } */
static const struct slot holder_slots[] = { { "S", &t_s, 0 }, { "W", &t_s, 1 } };
static const struct mtype t_holder = { K_STRUCT, "holder", 2, holder_slots, 0, 0, 0 };

/* list<s> */
static const struct slot list_s_value = { "value", &t_s, 0 };
static const struct mtype t_list_s = { K_LIST, "list<s>", 0, 0, &list_s_value, 0, 0 };

/* node { Kids: list<node>, Parent: weak<node> } */
static const struct mtype t_node;
static const struct slot list_node_value = { "value", &t_node, 0 };
static const struct mtype t_list_node = { K_LIST, "list<node>", 0, 0, &list_node_value, 0, 0 };
static const struct slot node_slots[] = { { "Kids", &t_list_node, 0 }, { "Parent", &t_node, 1 } };
static const struct mtype t_node = { K_STRUCT, "node", 2, node_slots, 0, 0, 0 };

/* chain { Next: chain }, a strong cycle of types, which the model allows (it
 * has no #671 check). */
static const struct mtype t_chain;
static const struct slot chain_slots[] = { { "Next", &t_chain, 0 } };
static const struct mtype t_chain = { K_STRUCT, "chain", 1, chain_slots, 0, 0, 0 };

/* Trees: leaf, pair( leaf, leaf )[ a0: s ], link( link or leaf ). */
static const struct mtype t_leaf = { K_TREE, "leaf", 0, 0, 0, 0, 0 };
static const struct mtype *const pair_kids[] = { &t_leaf };
static const struct slot pair_slots[] = { { "a0", &t_s, 0 } };
static const struct mtype t_pair = { K_TREE, "pair", 1, pair_slots, 0, 1, pair_kids };
static const struct mtype t_link;
static const struct mtype *const link_kids[] = { &t_link, &t_leaf };
static const struct mtype t_link = { K_TREE, "link", 0, 0, 0, 2, link_kids };

/* ctx_s { S: s, N: int } */
static const struct slot ctx_s_slots[] = { { "S", &t_s, 0 }, { "N", &t_int, 0 } };
static const struct mtype t_ctx_s = { K_STRUCT, "ctx_s", 2, ctx_s_slots, 0, 0, 0 };

/* ctx_w { S: s, T: s, W: weak<s> } */
static const struct slot ctx_w_slots[] = {
	{ "S", &t_s, 0 }, { "T", &t_s, 0 }, { "W", &t_s, 1 }
};
static const struct mtype t_ctx_w = { K_STRUCT, "ctx_w", 3, ctx_w_slots, 0, 0, 0 };

/* ctx_lm { L: list<s>, M: map<int, s> } */
static const struct mtype t_map_s = { K_MAP, "map<int,s>", 0, 0, &list_s_value, 0, 0 };
static const struct slot ctx_lm_slots[] = { { "L", &t_list_s, 0 }, { "M", &t_map_s, 0 } };
static const struct mtype t_ctx_lm = { K_STRUCT, "ctx_lm", 2, ctx_lm_slots, 0, 0, 0 };

/* ctx_nl { N: int, L: list<int> } */
static const struct slot int_value = { "value", &t_int, 0 };
static const struct mtype t_list_int = { K_LIST, "list<int>", 0, 0, &int_value, 0, 0 };
static const struct slot ctx_nl_slots[] = { { "N", &t_int, 0 }, { "L", &t_list_int, 0 } };
static const struct mtype t_ctx_nl = { K_STRUCT, "ctx_nl", 2, ctx_nl_slots, 0, 0, 0 };

/* What the actions leave for the cases to look at. The cases are C, not
 * modelled code, so they look where no colm program could. */
static struct weak *g_w, *g_w2;
static struct obj *g_hold;

#define MILLION 1000000

/* A struct is freed when its last strong reference goes: a weak reference to
 * it reads nil right after. */
static void free_last_ref( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *h = obj_new( m, &t_holder );
	struct obj *x = obj_new( m, &t_s );
	struct obj *y = obj_new( m, &t_s );
	struct weak *w = weak_new( m, x );
	struct path hs = path_field( path_obj( h ), 0 );
	struct path hw = path_field( path_obj( h ), 1 );

	/* h->S = x, and the local goes: h holds it. */
	path_set( m, &hs, v_obj( x ) );
	obj_downref( m, x );
	CHECK( weak_get( w ) == x );

	path_set( m, &hs, v_nil() );
	CHECK( weak_get( w ) == 0 );

	/* A weak field doesn't hold its target. */
	path_set( m, &hw, v_obj( y ) );
	CHECK_PATH( m, hw, "s#1{N: 0}" );
	obj_downref( m, y );
	CHECK_PATH( m, hw, "nil" );

	weak_free( m, w );
	obj_downref( m, h );
	model_free( m );
}

/* A struct that only a tree attribute holds lives while a copy of the tree
 * does. A weak attribute reads nil once its target is freed. */
static void tree_attr_holds( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *x = obj_new( m, &t_s );
	struct obj *y = obj_new( m, &t_s );
	struct weak *w = weak_new( m, x );
	struct tree *t, *copy, *t2, *p;

	t = tree_node( m, &t_pair, 2, tree_leaf( m, &t_leaf, "x" ), tree_leaf( m, &t_leaf, "y" ) );
	p = tree_ptr( m, x );
	tree_set_attr( m, t, 0, p );
	tree_downref( m, p );
	obj_downref( m, x );
	CHECK( weak_get( w ) == x );

	/* A copy shares the tree, and so the pointer tree. */
	copy = t;
	tree_upref( m, copy );
	tree_downref( m, t );
	CHECK( weak_get( w ) == x );
	tree_downref( m, copy );
	CHECK( weak_get( w ) == 0 );

	t2 = tree_node( m, &t_pair, 2, tree_leaf( m, &t_leaf, "x" ), tree_leaf( m, &t_leaf, "y" ) );
	p = tree_weak_ptr( m, y );
	tree_set_attr( m, t2, 0, p );
	tree_downref( m, p );
	CHECK( tree_ptr_get( tree_attr( t2, 0 ) ) == y );
	obj_downref( m, y );
	CHECK( tree_ptr_get( tree_attr( t2, 0 ) ) == 0 );
	CHECK_DUMP( m, v_tree( t2 ), "pair#1(leaf#2\"x\", leaf#3\"y\")[a0: wptr#4->nil]" );

	tree_downref( m, t2 );
	weak_free( m, w );
	model_free( m );
}

/* A parent with a list of kids, each linked back by a weak Parent: dropping
 * the parent frees all of them. */
static void parent_child( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *root = obj_new( m, &t_node );
	struct obj *kids = list_new( m, &t_list_node );
	struct path root_kids = path_field( path_obj( root ), 0 );
	struct weak *wk[3], *wr;
	int i;

	path_set( m, &root_kids, v_obj( kids ) );
	obj_downref( m, kids );

	for ( i = 0; i < 3; i++ ) {
		struct obj *k = obj_new( m, &t_node );
		struct path parent = path_field( path_obj( k ), 1 );
		path_set( m, &parent, v_obj( root ) );
		list_push_tail( m, &root_kids, v_obj( k ) );
		wk[i] = weak_new( m, k );
		obj_downref( m, k );
	}

	CHECK_DUMP( m, v_obj( root ), "node#1{Kids: list<node>#2[node#3{Kids: nil, Parent: "
			"weak->@1}, node#4{Kids: nil, Parent: weak->@1}, node#5{Kids: nil, "
			"Parent: weak->@1}], Parent: weak->nil}" );

	wr = weak_new( m, root );
	obj_downref( m, root );
	CHECK( weak_get( wr ) == 0 );
	for ( i = 0; i < 3; i++ ) {
		CHECK( weak_get( wk[i] ) == 0 );
		weak_free( m, wk[i] );
	}
	weak_free( m, wr );

	/* Only the global is left. */
	CHECK( m->nlive[K_STRUCT] == 1 && m->nlive[K_LIST] == 0 && m->nlive[K_ELEMENT] == 0 );
	model_free( m );
}

/* A list of a million structs, a chain of a million through a strong field,
 * and a tree a million deep are freed without exhausting the C stack (4). */
static void free_million( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *l = list_new( m, &t_list_s );
	struct path lp = path_obj( l );
	struct obj *head = 0;
	struct tree *t;
	int i;

	for ( i = 0; i < MILLION; i++ ) {
		struct obj *x = obj_new( m, &t_s );
		list_push_tail( m, &lp, v_obj( x ) );
		obj_downref( m, x );
	}
	CHECK( list_length( m, &lp ) == MILLION );
	obj_downref( m, l );
	CHECK( m->nlive[K_STRUCT] == 1 && m->nlive[K_ELEMENT] == 0 );

	for ( i = 0; i < MILLION; i++ ) {
		struct obj *n = obj_new( m, &t_chain );
		struct path next = path_field( path_obj( n ), 0 );
		path_set( m, &next, v_obj( head ) );
		obj_downref( m, head );
		head = n;
	}
	obj_downref( m, head );
	CHECK( m->nlive[K_STRUCT] == 1 );

	t = tree_leaf( m, &t_leaf, "x" );
	for ( i = 0; i < MILLION; i++ )
		t = tree_node( m, &t_link, 1, t );
	tree_downref( m, t );
	CHECK( m->nlive[K_TREE] == 0 );

	model_free( m );
}

/* A case that forgets a struct: the leak check sees it. */
static void lost_struct( int fence )
{
	struct model *m = model_new( 0, fence );
	obj_new( m, &t_s );
	model_free( m );
}

/* A second downref: the state check sees it. */
static void double_free( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *x = obj_new( m, &t_s );
	obj_downref( m, x );
	obj_downref( m, x );
	model_free( m );
}

/* Puts a new struct in this->S, and keeps a weak reference to the old one. */
static void act_replace( struct model *m, struct parser *p, char tok )
{
	struct path s = path_field( path_ctx(), 0 );
	struct value old = path_get( m, &s );
	struct obj *n = obj_new( m, &t_s );
	(void)p; (void)tok;

	g_w = weak_new( m, old.u.o );
	value_release( m, old );
	path_set( m, &s, v_obj( n ) );
	obj_downref( m, n );
}

static const struct grammar g_replace = { "replace", .primary = { ['a'] = act_replace } };

static struct obj *new_ctx_s( struct model *m )
{
	struct obj *c = obj_new( m, &t_ctx_s );
	struct obj *x = obj_new( m, &t_s );
	struct path s = path_field( path_obj( c ), 0 );
	path_set( m, &s, v_obj( x ) );
	obj_downref( m, x );
	return c;
}

/* A struct that an action dropped, which the parser can still back up over,
 * is kept until the parser is freed, even past a commit point (7). */
static void undo_keeps_dropped( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_replace, c );

	parser_send( m, p, "(a)" );
	CHECK( weak_get( g_w ) != 0 );
	parser_finish( m, p );
	CHECK( weak_get( g_w ) != 0 );
	obj_downref( m, &p->h );
	CHECK( weak_get( g_w ) == 0 );

	weak_free( m, g_w );
	obj_downref( m, c );
	model_free( m );
}

/* Puts a new struct in this->S, and keeps a weak reference to it. */
static void act_new_s( struct model *m, struct parser *p, char tok )
{
	struct path s = path_field( path_ctx(), 0 );
	struct obj *n = obj_new( m, &t_s );
	(void)p; (void)tok;

	g_w = weak_new( m, n );
	path_set( m, &s, v_obj( n ) );
	obj_downref( m, n );
}

static const struct grammar g_new_s = { "new_s", .primary = { ['a'] = act_new_s } };

/* A struct that only the undone change held is freed by the undo (7). */
static void undo_frees_new( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m ), *ctx;
	struct parser *p = new_parser( m, &g_new_s, c );

	parser_send( m, p, "(a" );
	CHECK( weak_get( g_w ) != 0 );
	parser_send( m, p, "!" );
	CHECK( weak_get( g_w ) == 0 );
	parser_finish( m, p );

	ctx = parser_context( m, p );
	CHECK_DUMP( m, v_obj( ctx ), "ctx_s#1{S: s#2{N: 0}, N: 0}" );
	obj_downref( m, ctx );

	weak_free( m, g_w );
	obj_downref( m, &p->h );
	obj_downref( m, c );
	model_free( m );
}

/* Writes through a struct only the action's local holds, then drops it. */
static void act_local( struct model *m, struct parser *p, char tok )
{
	struct obj *l = obj_new( m, &t_s );
	struct path n = path_field( path_obj( l ), 0 );
	(void)p; (void)tok;

	g_w = weak_new( m, l );
	path_set( m, &n, v_int( 1 ) );
	obj_downref( m, l );
}

static const struct grammar g_local = { "local", .primary = { ['a'] = act_local } };

/* The record holds the struct a write goes through (backing-up rule 1):
 * backing up writes into it, then frees it. */
static void undo_through_local( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_local, c );
	struct path n;
	struct value v;

	parser_send( m, p, "(a" );
	CHECK( weak_get( g_w ) != 0 );
	n = path_field( path_obj( weak_get( g_w ) ), 0 );
	v = path_get( m, &n );
	CHECK( v.tag == V_INT && v.u.i == 1 );
	parser_send( m, p, "!" );
	CHECK( weak_get( g_w ) == 0 );
	parser_finish( m, p );

	weak_free( m, g_w );
	obj_downref( m, &p->h );
	obj_downref( m, c );
	model_free( m );
}

/* this->W = this->T */
static void act_w_to_t( struct model *m, struct parser *p, char tok )
{
	struct path w = path_field( path_ctx(), 2 );
	struct path t = path_field( path_ctx(), 1 );
	struct value v = path_get( m, &t );
	(void)p; (void)tok;
	path_set( m, &w, v );
	value_release( m, v );
}

/* this->W = a new struct, which g_hold keeps. */
static void act_w_to_new( struct model *m, struct parser *p, char tok )
{
	struct path w = path_field( path_ctx(), 2 );
	(void)p; (void)tok;
	g_hold = obj_new( m, &t_s );
	path_set( m, &w, v_obj( g_hold ) );
}

/* this->W = this->S */
static void act_w_to_s( struct model *m, struct parser *p, char tok )
{
	struct path w = path_field( path_ctx(), 2 );
	struct path s = path_field( path_ctx(), 0 );
	struct value v = path_get( m, &s );
	(void)p; (void)tok;
	path_set( m, &w, v );
	value_release( m, v );
}

static void act_log_w( struct model *m, struct parser *p, char tok )
{
	struct path w = path_field( path_ctx(), 2 );
	struct value v = path_get( m, &w );
	char *d = value_dump( m, v );
	(void)p; (void)tok;
	model_log( m, "%s", d );
	free( d );
	value_release( m, v );
}

static const struct grammar g_weak1 = { "weak1", .primary = { ['a'] = act_w_to_t } };

static const struct grammar g_weak2 = { "weak2",
	.primary = { ['a'] = act_w_to_new, ['b'] = act_w_to_s, ['c'] = act_log_w },
	.alt = { ['c'] = act_log_w }
};

static struct obj *new_ctx_w( struct model *m )
{
	struct obj *c = obj_new( m, &t_ctx_w );
	struct obj *a = obj_new( m, &t_s ), *b = obj_new( m, &t_s );
	struct path s = path_field( path_obj( c ), 0 );
	struct path t = path_field( path_obj( c ), 1 );
	struct path w = path_field( path_obj( c ), 2 );
	path_set( m, &s, v_obj( a ) );
	path_set( m, &t, v_obj( b ) );
	path_set( m, &w, v_obj( a ) );
	obj_downref( m, a );
	obj_downref( m, b );
	return c;
}

/* Backing up a weak write gives back its old target, and nil when that target
 * was freed in between (7). The record's old cell holds nothing. */
static void undo_weak_write( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_w( m ), *ctx;
	struct parser *p = new_parser( m, &g_weak1, c );

	parser_send( m, p, "(a" );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	ctx = parser_context( m, p );
	CHECK_DUMP( m, v_obj( ctx ), "ctx_w#1{S: s#2{N: 0}, T: s#3{N: 0}, W: weak->@2}" );
	obj_downref( m, ctx );
	obj_downref( m, &p->h );

	/* a points W at a new struct, b at S: b's record keeps the cell to the
	 * new struct, which is freed before b is undone. */
	p = new_parser( m, &g_weak2, c );
	parser_send( m, p, "(a(bc" );
	obj_downref( m, g_hold );
	parser_send( m, p, "!" );
	parser_send( m, p, ")" );
	parser_finish( m, p );
	CHECK_LOG( m, "s#1{N: 0}; nil" );

	obj_downref( m, &p->h );
	obj_downref( m, c );
	model_free( m );
}

/* Pops this->L's head and removes this->M's key 1. */
static void act_pop_remove( struct model *m, struct parser *p, char tok )
{
	struct path l = path_field( path_ctx(), 0 );
	struct path mp = path_field( path_ctx(), 1 );
	struct value v = list_pop_head( m, &l );
	struct value r = map_remove( m, &mp, 1 );
	(void)p; (void)tok;

	g_w = weak_new( m, v.u.o );
	g_w2 = weak_new( m, r.u.o );
	value_release( m, v );
	value_release( m, r );
}

static const struct grammar g_pop = { "pop", .primary = { ['a'] = act_pop_remove } };

static struct obj *new_s( struct model *m, long n )
{
	struct obj *x = obj_new( m, &t_s );
	struct path np = path_field( path_obj( x ), 0 );
	path_set( m, &np, v_int( n ) );
	return x;
}

static struct obj *new_ctx_lm( struct model *m )
{
	struct obj *c = obj_new( m, &t_ctx_lm );
	struct obj *l = list_new( m, &t_list_s ), *mp = map_new( m, &t_map_s );
	struct path lp = path_field( path_obj( c ), 0 );
	struct path mpp = path_field( path_obj( c ), 1 );
	long i;

	path_set( m, &lp, v_obj( l ) );
	path_set( m, &mpp, v_obj( mp ) );
	obj_downref( m, l );
	obj_downref( m, mp );
	for ( i = 1; i <= 2; i++ ) {
		struct obj *x = new_s( m, i ), *y = new_s( m, i * 10 );
		list_push_tail( m, &lp, v_obj( x ) );
		map_insert( m, &mpp, i, v_obj( y ) );
		obj_downref( m, x );
		obj_downref( m, y );
	}
	return c;
}

/* A pop and a remove in an action: backing up puts the element back. Where
 * the parser never backs up, the element is freed with the parser. */
static void undo_pop_remove( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_lm( m ), *ctx;
	struct parser *p = new_parser( m, &g_pop, c );

	parser_send( m, p, "(a" );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	CHECK( weak_get( g_w ) != 0 && weak_get( g_w2 ) != 0 );
	ctx = parser_context( m, p );
	CHECK_DUMP( m, v_obj( ctx ), "ctx_lm#1{L: list<s>#2[s#3{N: 1}, s#4{N: 2}], "
			"M: map<int,s>#5{1: s#6{N: 10}, 2: s#7{N: 20}}}" );
	obj_downref( m, ctx );
	obj_downref( m, &p->h );
	weak_free( m, g_w );
	weak_free( m, g_w2 );

	p = new_parser( m, &g_pop, c );
	parser_send( m, p, "a" );
	parser_finish( m, p );
	CHECK( weak_get( g_w ) != 0 && weak_get( g_w2 ) != 0 );
	obj_downref( m, &p->h );
	CHECK( weak_get( g_w ) == 0 && weak_get( g_w2 ) == 0 );
	weak_free( m, g_w );
	weak_free( m, g_w2 );

	obj_downref( m, c );
	model_free( m );
}

/* this->N = 7, and 1 onto this->L. */
static void act_inner( struct model *m, struct parser *p, char tok )
{
	struct path n = path_field( path_ctx(), 0 );
	struct path l = path_field( path_ctx(), 1 );
	(void)p; (void)tok;
	path_set( m, &n, v_int( 7 ) );
	list_push_tail( m, &l, v_int( 1 ) );
}

static const struct grammar g_inner = { "inner", .primary = { ['x'] = act_inner } };

/* A plain parse of this. */
static void act_parse_this( struct model *m, struct parser *p, char tok )
{
	static const struct item items[] = { { "x", 0, 0 } };
	struct path self = path_ctx();
	struct value this = path_get( m, &self );
	(void)p; (void)tok;
	model_parse( m, &g_inner, this.u.o, items, 1 );
	value_release( m, this );
}

static const struct grammar g_outer = { "outer", .primary = { ['a'] = act_parse_this } };

static struct obj *new_ctx_nl( struct model *m )
{
	struct obj *c = obj_new( m, &t_ctx_nl );
	struct obj *l = list_new( m, &t_list_int );
	struct path lp = path_field( path_obj( c ), 1 );
	path_set( m, &lp, v_obj( l ) );
	obj_downref( m, l );
	return c;
}

/* A plain parse in an action is undone with the action, and its parser is
 * freed (theory 1). */
static void undo_nested_parse( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_nl( m ), *ctx;
	struct parser *p = new_parser( m, &g_outer, c );

	parser_send( m, p, "(a" );
	CHECK( m->nlive[K_PARSER] == 2 );
	parser_send( m, p, "!" );
	CHECK( m->nlive[K_PARSER] == 1 );
	parser_finish( m, p );

	ctx = parser_context( m, p );
	CHECK_DUMP( m, v_obj( ctx ), "ctx_nl#1{N: 0, L: list<int>#2[]}" );
	obj_downref( m, ctx );

	obj_downref( m, &p->h );
	obj_downref( m, c );
	model_free( m );
}

static const struct grammar g_q = { .name = "q" };

/* Makes a parser, sends it "xy", and drops it. */
static void act_send_new( struct model *m, struct parser *p, char tok )
{
	struct parser *q = new_parser( m, &g_q, 0 );
	(void)p; (void)tok;
	g_w = weak_new( m, &q->h );
	parser_send( m, q, "xy" );
	obj_downref( m, &q->h );
}

static const struct grammar g_send = { "send", .primary = { ['a'] = act_send_new } };

/* The record holds the parser an action sent to (backing-up rule 1): backing
 * up backs it up and frees it. Without a backup it is freed with the parser
 * the action belongs to. */
static void undo_send( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_send, c );

	parser_send( m, p, "(a" );
	CHECK( weak_get( g_w ) != 0 );
	CHECK( ( (struct parser*)weak_get( g_w ) )->steps == 2 );
	parser_send( m, p, "!" );
	CHECK( weak_get( g_w ) == 0 );
	parser_finish( m, p );
	obj_downref( m, &p->h );
	weak_free( m, g_w );

	p = new_parser( m, &g_send, c );
	parser_send( m, p, "a" );
	parser_finish( m, p );
	CHECK( weak_get( g_w ) != 0 );
	obj_downref( m, &p->h );
	CHECK( weak_get( g_w ) == 0 );
	weak_free( m, g_w );

	obj_downref( m, c );
	model_free( m );
}

/* this->N = 1 */
static void act_set_n( struct model *m, struct parser *p, char tok )
{
	struct path n = path_field( path_ctx(), 1 );
	(void)p; (void)tok;
	path_set( m, &n, v_int( 1 ) );
}

static const struct grammar g_set_n = { "set_n", .primary = { ['a'] = act_set_n } };

/* A commit releases no record: they go when the parser is freed. */
static void commit_keeps_records( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_set_n, c );

	parser_send( m, p, "(a)" );
	CHECK( m->nlive[K_RECORD] > 0 );
	parser_finish( m, p );
	CHECK( m->nlive[K_RECORD] > 0 );
	obj_downref( m, &p->h );
	CHECK( m->nlive[K_RECORD] == 0 && m->nlive[K_BLOCK] == 0 );

	obj_downref( m, c );
	model_free( m );
}

const struct tcase lifetime_cases[] = {
	{ "lifetime", "free_last_ref", free_last_ref, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "tree_attr_holds", tree_attr_holds, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "parent_child", parent_child, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "free_million", free_million, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "undo_keeps_dropped", undo_keeps_dropped, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "undo_frees_new", undo_frees_new, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "undo_through_local", undo_through_local, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "undo_weak_write", undo_weak_write, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "undo_pop_remove", undo_pop_remove, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "undo_nested_parse", undo_nested_parse, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "undo_send", undo_send, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "commit_keeps_records", commit_keeps_records, M_FENCE,
			EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "lost_struct", lost_struct, M_FENCE,
			EXPECT_LOST( "lost structs: 1" ), EXPECT_OK, 0 },
	{ "lifetime", "double_free", double_free, M_FENCE,
			EXPECT_BUG( "a freed struct was used" ), EXPECT_OK, 1 },
	{ 0 }
};
