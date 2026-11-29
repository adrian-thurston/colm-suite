/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * The copy at hand-off (theory 2): sharing and cycles kept, weak references
 * fixed up, parsers and inputs refused, streams shared, and what a cast or an
 * any hides from the declared types taken all the same. These call
 * fence_copy() directly, unless they are about new_parser()'s refusals.
 */

#include <stdlib.h>
#include <string.h>

#include "test.h"

static const struct slot s_slots[] = { { "N", &t_int, 0 } };
static const struct mtype t_s = { K_STRUCT, "s", 1, s_slots, 0, 0, 0 };
static const struct slot s_value = { "value", &t_s, 0 };
static const struct mtype t_list_s = { K_LIST, "list<s>", 0, 0, &s_value, 0, 0 };
static const struct mtype t_map_s = { K_MAP, "map<int,s>", 0, 0, &s_value, 0, 0 };
static const struct slot int_value = { "value", &t_int, 0 };
static const struct mtype t_list_int = { K_LIST, "list<int>", 0, 0, &int_value, 0, 0 };

/* Trees: h[ a0: s ], u, plain (declares nothing it holds), holder_l[ a0:
 * list<int> ], node2( two kids ), link( one kid ). */
static const struct slot h_slots[] = { { "a0", &t_s, 0 } };
static const struct mtype t_h = { K_TREE, "h", 1, h_slots, 0, 0, 0 };
static const struct mtype t_u = { K_TREE, "u", 0, 0, 0, 0, 0 };
static const struct mtype t_plain = { K_TREE, "plain", 0, 0, 0, 0, 0 };
static const struct slot holder_l_slots[] = { { "a0", &t_list_int, 0 } };
static const struct mtype t_holder_l = { K_TREE, "holder_l", 1, holder_l_slots, 0, 0, 0 };
static const struct mtype t_node2 = { K_TREE, "node2", 0, 0, 0, 0, 0 };
static const struct mtype t_link = { K_TREE, "link", 0, 0, 0, 0, 0 };

static struct path f1( struct obj *o, int i )
{
	return path_field( path_obj( o ), i );
}

static void set_obj( struct model *m, struct path p, struct obj *o )
{
	path_set( m, &p, v_obj( o ) );
	obj_downref( m, o );
}

static void set_tree( struct model *m, struct path p, struct tree *t )
{
	path_set( m, &p, v_tree( t ) );
	tree_downref( m, t );
}

static void set_attr( struct model *m, struct tree *t, int i, struct tree *a )
{
	tree_set_attr( m, t, i, a );
	tree_downref( m, a );
}

static struct value field( struct obj *o, int i )
{
	return ( (struct sobj*)o )->fields[i];
}

/* ctx_share { M: map<int,s>, L1: list<s>, L2: list<s>, T: h, U: u } */
static const struct slot ctx_share_slots[] = {
	{ "M", &t_map_s, 0 }, { "L1", &t_list_s, 0 }, { "L2", &t_list_s, 0 },
	{ "T", &t_h, 0 }, { "U", &t_u, 0 }
};
static const struct mtype t_ctx_share = { K_STRUCT, "ctx_share", 5, ctx_share_slots, 0, 0, 0 };

/* One struct in a map, in two lists (twice in one) and in a tree's
 * attribute: in the copy, the five places hold one object. */
static void copy_sharing( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_share ), *copy;
	struct obj *x = obj_new( m, &t_s );
	struct path cm = f1( c, 0 ), l1 = f1( c, 1 ), l2 = f1( c, 2 ), xn;
	struct tree *t = tree_leaf( m, &t_h, 0 );
	struct value v;
	const char *expect = "ctx_share#1{M: map<int,s>#2{1: s#3{N: 0}}, L1: list<s>#4[@3], "
			"L2: list<s>#5[@3, @3], T: h#6[a0: ptr#7->@3], U: u#8\"u\"}";

	set_obj( m, cm, map_new( m, &t_map_s ) );
	set_obj( m, l1, list_new( m, &t_list_s ) );
	set_obj( m, l2, list_new( m, &t_list_s ) );
	map_insert( m, &cm, 1, v_obj( x ) );
	list_push_tail( m, &l1, v_obj( x ) );
	list_push_tail( m, &l2, v_obj( x ) );
	list_push_tail( m, &l2, v_obj( x ) );
	set_attr( m, t, 0, tree_ptr( m, x ) );
	set_tree( m, f1( c, 3 ), t );
	set_tree( m, f1( c, 4 ), tree_leaf( m, &t_u, "u" ) );

	copy = fence_copy( m, c );
	CHECK_DUMP( m, v_obj( c ), expect );
	CHECK_DUMP( m, v_obj( copy ), expect );

	/* A tree that holds no reference is shared. One that does is not. */
	CHECK( field( copy, 4 ).u.t == field( c, 4 ).u.t && field( c, 4 ).u.t->refs == 2 );
	CHECK( field( copy, 3 ).u.t != field( c, 3 ).u.t );

	/* The copy's X is not X. */
	cm = f1( copy, 0 );
	v = map_find( m, &cm, 1 );
	CHECK( v.u.o != x );
	xn = f1( v.u.o, 0 );
	path_set( m, &xn, v_int( 5 ) );
	value_release( m, v );
	CHECK_DUMP( m, v_obj( c ), expect );

	obj_downref( m, copy );
	obj_downref( m, x );
	obj_downref( m, c );
	model_free( m );
}

/* node { Kids: list<node>, Parent: weak<node>, Next: weak<node> } */
static const struct mtype t_node;
static const struct slot node_value = { "value", &t_node, 0 };
static const struct mtype t_list_node = { K_LIST, "list<node>", 0, 0, &node_value, 0, 0 };
static const struct slot node_slots[] = {
	{ "Kids", &t_list_node, 0 }, { "Parent", &t_node, 1 }, { "Next", &t_node, 1 }
};
static const struct mtype t_node = { K_STRUCT, "node", 3, node_slots, 0, 0, 0 };

/* Parent links and a ring of weak references point into the copy. */
static void copy_cycles( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *root = obj_new( m, &t_node ), *copy, *kid, *k[3];
	struct path kids = f1( root, 0 );
	const char *expect = "node#1{Kids: list<node>#2[node#3{Kids: nil, Parent: weak->@1, "
			"Next: weak->@4}, node#4{Kids: nil, Parent: weak->@1, Next: weak->@5}, "
			"node#5{Kids: nil, Parent: weak->@1, Next: weak->@3}], Parent: weak->nil, "
			"Next: weak->nil}";
	int i;

	set_obj( m, kids, list_new( m, &t_list_node ) );
	for ( i = 0; i < 3; i++ ) {
		struct path parent;
		k[i] = obj_new( m, &t_node );
		parent = f1( k[i], 1 );
		path_set( m, &parent, v_obj( root ) );
		list_push_tail( m, &kids, v_obj( k[i] ) );
	}
	for ( i = 0; i < 3; i++ ) {
		struct path next = f1( k[i], 2 );
		path_set( m, &next, v_obj( k[( i + 1 ) % 3] ) );
	}
	for ( i = 0; i < 3; i++ )
		obj_downref( m, k[i] );

	copy = fence_copy( m, root );
	CHECK_DUMP( m, v_obj( root ), expect );
	CHECK_DUMP( m, v_obj( copy ), expect );
	CHECK( copy != root );
	kid = ( (struct list*)field( copy, 0 ).u.o )->head->val.u.o;
	CHECK( weak_get( field( kid, 1 ).u.w ) == copy );

	obj_downref( m, copy );
	obj_downref( m, root );
	model_free( m );
}

/* ctx_w2 { S: s, W1: weak<s>, W2: weak<s> } */
static const struct slot ctx_w2_slots[] = {
	{ "S", &t_s, 0 }, { "W1", &t_s, 1 }, { "W2", &t_s, 1 }
};
static const struct mtype t_ctx_w2 = { K_STRUCT, "ctx_w2", 3, ctx_w2_slots, 0, 0, 0 };

/* A weak reference to a struct the context doesn't hold strongly is nil in
 * the copy; one to a struct it holds points at the copy. */
static void copy_weak_outside( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_w2 ), *copy;
	struct obj *x = obj_new( m, &t_s ), *y = obj_new( m, &t_s );
	struct path s = f1( c, 0 ), w1 = f1( c, 1 ), w2 = f1( c, 2 );

	path_set( m, &s, v_obj( x ) );
	path_set( m, &w1, v_obj( y ) );
	path_set( m, &w2, v_obj( x ) );

	copy = fence_copy( m, c );
	CHECK_DUMP( m, v_obj( c ), "ctx_w2#1{S: s#2{N: 0}, W1: weak->out, W2: weak->@2}" );
	CHECK_DUMP( m, v_obj( copy ), "ctx_w2#1{S: s#2{N: 0}, W1: weak->nil, W2: weak->@2}" );
	CHECK( weak_get( field( copy, 2 ).u.w ) == field( copy, 0 ).u.o );
	CHECK( field( copy, 0 ).u.o != x );

	obj_downref( m, copy );
	obj_downref( m, x );
	obj_downref( m, y );
	obj_downref( m, c );
	model_free( m );
}

/* Contexts whose declared types can hold a parser or an input. */
static const struct slot ctx_q_slots[] = { { "Q", &t_parser, 0 } };
static const struct mtype t_ctx_q = { K_STRUCT, "ctx_q", 1, ctx_q_slots, 0, 0, 0 };
static const struct slot parser_value = { "value", &t_parser, 0 };
static const struct mtype t_list_parser = { K_LIST, "list<parser>", 0, 0, &parser_value, 0, 0 };
static const struct slot ctx_lq_slots[] = { { "L", &t_list_parser, 0 } };
static const struct mtype t_ctx_lq = { K_STRUCT, "ctx_lq", 1, ctx_lq_slots, 0, 0, 0 };
static const struct slot ctx_i_slots[] = { { "I", &t_input, 0 } };
static const struct mtype t_ctx_i = { K_STRUCT, "ctx_i", 1, ctx_i_slots, 0, 0, 0 };

static const struct grammar g_none = { .name = "none" };

static void refuse_case( int fence, const struct mtype *type )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, type );
	struct parser *p = new_parser( m, &g_none, c );
	obj_downref( m, &p->h );
	obj_downref( m, c );
	model_free( m );
}

static void copy_refuse_parser( int fence )
{
	refuse_case( fence, &t_ctx_q );
}

static void copy_refuse_list_parser( int fence )
{
	refuse_case( fence, &t_ctx_lq );
}

static void copy_refuse_input( int fence )
{
	refuse_case( fence, &t_ctx_i );
}

/* ctx_any { A: any }, and what is under the any. */
static const struct slot ctx_any_slots[] = { { "A", &t_any, 0 } };
static const struct mtype t_ctx_any = { K_STRUCT, "ctx_any", 1, ctx_any_slots, 0, 0, 0 };
static const struct slot qtree_slots[] = { { "a0", &t_parser, 0 } };
static const struct mtype t_qtree = { K_TREE, "qtree", 1, qtree_slots, 0, 0, 0 };
static const struct slot itree_slots[] = { { "a0", &t_input, 0 } };
static const struct mtype t_itree = { K_TREE, "itree", 1, itree_slots, 0, 0, 0 };

/* A parser, or its input, in a pointer tree under an any, which the declared
 * types don't see. The copy's walk does, and stops. */
static void hidden_case( int fence, int input )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_any );
	struct parser *q = new_parser( m, &g_none, 0 );
	struct tree *t = tree_leaf( m, input ? &t_itree : &t_qtree, 0 );
	struct obj *in = parser_gets( m, q );
	struct parser *p;

	set_attr( m, t, 0, tree_ptr( m, input ? in : &q->h ) );
	set_tree( m, f1( c, 0 ), t );
	CHECK( !type_can_hold( &t_ctx_any, K_PARSER ) && !type_can_hold( &t_ctx_any, K_INPUT ) );

	p = new_parser( m, &g_none, c );
	obj_downref( m, &p->h );
	obj_downref( m, in );
	obj_downref( m, &q->h );
	obj_downref( m, c );
	model_free( m );
}

static void copy_hidden_parser( int fence )
{
	hidden_case( fence, 0 );
}

static void copy_hidden_input( int fence )
{
	hidden_case( fence, 1 );
}

/* ctx_wq { W: weak<parser>, V: weak<_input> } */
static const struct slot ctx_wq_slots[] = { { "W", &t_parser, 1 }, { "V", &t_input, 1 } };
static const struct mtype t_ctx_wq = { K_STRUCT, "ctx_wq", 2, ctx_wq_slots, 0, 0, 0 };

/* A weak reference to a parser or an input isn't followed, and is nil in the
 * copy. */
static void copy_weak_parser( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_wq ), *copy;
	struct parser *q = new_parser( m, &g_none, 0 ), *p;
	struct obj *in = parser_gets( m, q );
	struct path w = f1( c, 0 ), v = f1( c, 1 );

	path_set( m, &w, v_obj( &q->h ) );
	path_set( m, &v, v_obj( in ) );

	copy = fence_copy( m, c );
	CHECK_DUMP( m, v_obj( c ), "ctx_wq#1{W: weak->out, V: weak->out}" );
	CHECK_DUMP( m, v_obj( copy ), "ctx_wq#1{W: weak->nil, V: weak->nil}" );
	obj_downref( m, copy );

	/* Nor does a new parser on it refuse it. */
	p = new_parser( m, &g_none, c );
	obj_downref( m, &p->h );

	obj_downref( m, in );
	obj_downref( m, &q->h );
	obj_downref( m, c );
	model_free( m );
}

/* ctx_cast { T: plain } */
static const struct slot ctx_cast_slots[] = { { "T", &t_plain, 0 } };
static const struct mtype t_ctx_cast = { K_STRUCT, "ctx_cast", 1, ctx_cast_slots, 0, 0, 0 };

/* A field declared plain, which can't hold a list, holds a plain node whose
 * kid is a node that holds one, as a cast leaves it (#755). The copy takes the
 * list all the same. */
static void copy_cast_list( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_cast ), *copy, *l = list_new( m, &t_list_int ), *cl;
	struct tree *hl = tree_leaf( m, &t_holder_l, 0 ), *ct;
	struct path lp = path_obj( l ), clp;

	list_push_tail( m, &lp, v_int( 1 ) );
	set_attr( m, hl, 0, tree_ptr( m, l ) );
	set_tree( m, f1( c, 0 ), tree_node( m, &t_plain, 1, hl ) );
	CHECK( !type_can_hold( &t_ctx_cast, K_LIST ) );

	copy = fence_copy( m, c );
	CHECK_DUMP( m, v_obj( copy ), "ctx_cast#1{T: plain#2(holder_l#3[a0: ptr#4->"
			"list<int>#5[1]])}" );
	ct = field( copy, 0 ).u.t;
	CHECK( ct != field( c, 0 ).u.t && tree_kid( ct, 0 ) != hl );
	cl = tree_ptr_get( tree_attr( tree_kid( ct, 0 ), 0 ) );
	CHECK( cl != l );

	clp = path_obj( cl );
	list_push_tail( m, &clp, v_int( 2 ) );
	CHECK_DUMP( m, v_obj( l ), "list<int>#1[1]" );

	obj_downref( m, copy );
	obj_downref( m, l );
	obj_downref( m, c );
	model_free( m );
}

/* An any holding a tree whose attribute holds a struct: the struct is copied. */
static void copy_any_struct( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_any ), *copy, *x = obj_new( m, &t_s );
	struct tree *t = tree_leaf( m, &t_h, 0 );

	set_attr( m, t, 0, tree_ptr( m, x ) );
	set_tree( m, f1( c, 0 ), t );

	copy = fence_copy( m, c );
	CHECK_DUMP( m, v_obj( copy ), "ctx_any#1{A: h#2[a0: ptr#3->s#4{N: 0}]}" );
	CHECK( tree_ptr_get( tree_attr( field( copy, 0 ).u.t, 0 ) ) != x );

	obj_downref( m, copy );
	obj_downref( m, x );
	obj_downref( m, c );
	model_free( m );
}

/* ctx_st2 { S: stream, W: weak<stream> }, ctx_st3 { W: weak<stream> } */
static const struct slot ctx_st2_slots[] = { { "S", &t_stream, 0 }, { "W", &t_stream, 1 } };
static const struct mtype t_ctx_st2 = { K_STRUCT, "ctx_st2", 2, ctx_st2_slots, 0, 0, 0 };
static const struct slot ctx_st3_slots[] = { { "W", &t_stream, 1 } };
static const struct mtype t_ctx_st3 = { K_STRUCT, "ctx_st3", 1, ctx_st3_slots, 0, 0, 0 };

/* A stream is shared. A weak reference to it is the stream itself when the
 * copy holds it strongly, and nil when it doesn't. */
static void copy_stream( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_st2 ), *c3 = obj_new( m, &t_ctx_st3 ), *copy;
	struct obj *st = stream_new( m, "abc" );
	struct path s = f1( c, 0 ), w = f1( c, 1 ), w3 = f1( c3, 0 );
	long refs;

	path_set( m, &s, v_obj( st ) );
	path_set( m, &w, v_obj( st ) );
	path_set( m, &w3, v_obj( st ) );
	refs = st->refs;

	copy = fence_copy( m, c );
	CHECK( field( copy, 0 ).u.o == st && st->refs == refs + 1 );
	CHECK( weak_get( field( copy, 1 ).u.w ) == st );
	obj_downref( m, copy );

	copy = fence_copy( m, c3 );
	CHECK( weak_get( field( copy, 0 ).u.w ) == 0 );
	obj_downref( m, copy );

	obj_downref( m, st );
	obj_downref( m, c3 );
	obj_downref( m, c );
	model_free( m );
}

/* ctx_tp { T: node2 } */
static const struct slot ctx_tp_slots[] = { { "T", &t_node2, 0 } };
static const struct mtype t_ctx_tp = { K_STRUCT, "ctx_tp", 1, ctx_tp_slots, 0, 0, 0 };

/* Only the nodes on the path to the attribute that holds a reference are
 * copied. */
static void copy_tree_path( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_tp ), *copy, *x = obj_new( m, &t_s );
	struct tree *la = tree_leaf( m, &t_h, 0 ), *lb = tree_leaf( m, &t_u, "b" );
	struct tree *n2 = tree_node( m, &t_node2, 2, la, lb );
	struct tree *n3 = tree_node( m, &t_node2, 2, tree_leaf( m, &t_u, "c" ),
			tree_leaf( m, &t_u, "d" ) );
	struct tree *ct;

	set_attr( m, la, 0, tree_ptr( m, x ) );
	set_tree( m, f1( c, 0 ), tree_node( m, &t_node2, 2, n2, n3 ) );

	copy = fence_copy( m, c );
	ct = field( copy, 0 ).u.t;
	CHECK( ct != field( c, 0 ).u.t );
	CHECK( tree_kid( ct, 0 ) != n2 && tree_kid( ct, 1 ) == n3 );
	CHECK( tree_kid( tree_kid( ct, 0 ), 0 ) != la && tree_kid( tree_kid( ct, 0 ), 1 ) == lb );
	CHECK_DUMP( m, v_obj( copy ), "ctx_tp#1{T: node2#2(node2#3(h#4[a0: ptr#5->s#6{N: 0}], "
			"u#7\"b\"), node2#8(u#9\"c\", u#10\"d\"))}" );

	obj_downref( m, copy );
	obj_downref( m, x );
	obj_downref( m, c );
	model_free( m );
}

/* ctx_big { L: list<s>, T: link } */
static const struct slot ctx_big_slots[] = { { "L", &t_list_s, 0 }, { "T", &t_link, 0 } };
static const struct mtype t_ctx_big = { K_STRUCT, "ctx_big", 2, ctx_big_slots, 0, 0, 0 };

#define MILLION 1000000

/* A list of a million structs, and a tree a million deep with a reference at
 * its bottom, are copied without exhausting the C stack. */
static void copy_large( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_big ), *copy, *x = obj_new( m, &t_s );
	struct path l = f1( c, 0 );
	struct tree *t, *ct, *ot;
	int i;

	set_obj( m, l, list_new( m, &t_list_s ) );
	for ( i = 0; i < MILLION; i++ ) {
		struct obj *e = obj_new( m, &t_s );
		list_push_tail( m, &l, v_obj( e ) );
		obj_downref( m, e );
	}

	copy = fence_copy( m, c );
	CHECK( ( (struct list*)field( copy, 0 ).u.o )->length == MILLION );
	CHECK( m->copy_stats.structs == MILLION + 2 );
	obj_downref( m, copy );
	set_obj( m, l, list_new( m, &t_list_s ) );

	t = tree_leaf( m, &t_h, 0 );
	set_attr( m, t, 0, tree_ptr( m, x ) );
	for ( i = 0; i < MILLION; i++ )
		t = tree_node( m, &t_link, 1, t );
	set_tree( m, f1( c, 1 ), t );

	copy = fence_copy( m, c );
	ct = field( copy, 1 ).u.t;
	ot = field( c, 1 ).u.t;
	for ( i = 0; i < MILLION; i++ ) {
		CHECK( ct != ot );
		ct = tree_kid( ct, 0 );
		ot = tree_kid( ot, 0 );
	}
	CHECK( tree_ptr_get( tree_attr( ct, 0 ) ) != x );

	obj_downref( m, copy );
	obj_downref( m, x );
	obj_downref( m, c );
	model_free( m );
}

#define FENCE( name, fn, expect ) { "copy", name, fn, M_FENCE, expect, EXPECT_OK, 0 }

const struct tcase copy_cases[] = {
	FENCE( "copy_sharing", copy_sharing, EXPECT_OK ),
	FENCE( "copy_cycles", copy_cycles, EXPECT_OK ),
	FENCE( "copy_weak_outside", copy_weak_outside, EXPECT_OK ),
	FENCE( "copy_refuse_parser", copy_refuse_parser,
			EXPECT_REFUSED( "a new parser's context can hold a parser" ) ),
	FENCE( "copy_refuse_list_parser", copy_refuse_list_parser,
			EXPECT_REFUSED( "a new parser's context can hold a parser" ) ),
	FENCE( "copy_refuse_input", copy_refuse_input,
			EXPECT_REFUSED( "a new parser's context can hold an input" ) ),
	FENCE( "copy_hidden_parser", copy_hidden_parser,
			EXPECT_FATAL( "the context given to a new parser reaches a parser" ) ),
	FENCE( "copy_hidden_input", copy_hidden_input,
			EXPECT_FATAL( "the context given to a new parser reaches an input" ) ),
	FENCE( "copy_weak_parser", copy_weak_parser, EXPECT_OK ),
	FENCE( "copy_cast_list", copy_cast_list, EXPECT_OK ),
	FENCE( "copy_any_struct", copy_any_struct, EXPECT_OK ),
	FENCE( "copy_stream", copy_stream, EXPECT_OK ),
	FENCE( "copy_tree_path", copy_tree_path, EXPECT_OK ),
	FENCE( "copy_large", copy_large, EXPECT_OK ),
	{ 0 }
};
