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

const struct tcase lifetime_cases[] = {
	{ "lifetime", "free_last_ref", free_last_ref, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "tree_attr_holds", tree_attr_holds, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "parent_child", parent_child, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "free_million", free_million, M_FENCE, EXPECT_OK, EXPECT_OK, 0 },
	{ "lifetime", "lost_struct", lost_struct, M_FENCE,
			EXPECT_LOST( "lost structs: 1" ), EXPECT_OK, 0 },
	{ "lifetime", "double_free", double_free, M_FENCE,
			EXPECT_BUG( "a freed struct was used" ), EXPECT_OK, 1 },
	{ 0 }
};
