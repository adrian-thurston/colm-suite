/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * Interference: one case for each way outside code can reach what a parser can
 * back up over. Each runs with the fence on, where the interference can't be
 * written (refused) or doesn't reach the parser's data (ok), or ends in a clean
 * stop, and with it off, as on main, where the backstop must stop it cleanly.
 *
 * Each case, unless it says otherwise, sets up a context C, makes a parser on
 * it, sends "(a", makes the outside change, sends "!", and finishes. a's
 * primary action makes the change named; the alternative path has no actions.
 */

#include <stdlib.h>
#include <string.h>

#include "test.h"

/* s { N: int } */
static const struct slot s_slots[] = { { "N", &t_int, 0 } };
static const struct mtype t_s = { K_STRUCT, "s", 1, s_slots, 0, 0, 0 };

/* ctx_s { S: s, N: int } */
static const struct slot ctx_s_slots[] = { { "S", &t_s, 0 }, { "N", &t_int, 0 } };
static const struct mtype t_ctx_s = { K_STRUCT, "ctx_s", 2, ctx_s_slots, 0, 0, 0 };

/* list<int>, map<int,int>, ctx_l { L: list<int> }, ctx_m { M: map<int,int> } */
static const struct slot int_value = { "value", &t_int, 0 };
static const struct mtype t_list_int = { K_LIST, "list<int>", 0, 0, &int_value, 0, 0 };
static const struct mtype t_map_int = { K_MAP, "map<int,int>", 0, 0, &int_value, 0, 0 };
static const struct slot ctx_l_slots[] = { { "L", &t_list_int, 0 } };
static const struct mtype t_ctx_l = { K_STRUCT, "ctx_l", 1, ctx_l_slots, 0, 0, 0 };
static const struct slot ctx_m_slots[] = { { "M", &t_map_int, 0 } };
static const struct mtype t_ctx_m = { K_STRUCT, "ctx_m", 1, ctx_m_slots, 0, 0, 0 };

/* leaf, pair( leaf, leaf )[ a0: s ], ctx_t { T: pair } */
static const struct mtype t_leaf = { K_TREE, "leaf", 0, 0, 0, 0, 0 };
static const struct mtype *const pair_kids[] = { &t_leaf };
static const struct slot pair_slots[] = { { "a0", &t_s, 0 } };
static const struct mtype t_pair = { K_TREE, "pair", 1, pair_slots, 0, 1, pair_kids };
static const struct slot ctx_t_slots[] = { { "T", &t_pair, 0 } };
static const struct mtype t_ctx_t = { K_STRUCT, "ctx_t", 1, ctx_t_slots, 0, 0, 0 };

/* ctx_q { Q: parser }, ctx_any { A: any }, and the tree under the any,
 * qtree[ a0: parser ]. */
static const struct slot ctx_q_slots[] = { { "Q", &t_parser, 0 } };
static const struct mtype t_ctx_q = { K_STRUCT, "ctx_q", 1, ctx_q_slots, 0, 0, 0 };
static const struct slot ctx_any_slots[] = { { "A", &t_any, 0 } };
static const struct mtype t_ctx_any = { K_STRUCT, "ctx_any", 1, ctx_any_slots, 0, 0, 0 };
static const struct slot qtree_slots[] = { { "a0", &t_parser, 0 } };
static const struct mtype t_qtree = { K_TREE, "qtree", 1, qtree_slots, 0, 0, 0 };

/* ctx_st { S: stream }, box { L: list<int> } */
static const struct slot ctx_st_slots[] = { { "S", &t_stream, 0 } };
static const struct mtype t_ctx_st = { K_STRUCT, "ctx_st", 1, ctx_st_slots, 0, 0, 0 };
static const struct slot box_slots[] = { { "L", &t_list_int, 0 } };
static const struct mtype t_box = { K_STRUCT, "box", 1, box_slots, 0, 0, 0 };

/* The global, g { N: int, L: list<int> } */
static const struct slot g_slots[] = { { "N", &t_int, 0 }, { "L", &t_list_int, 0 } };
static const struct mtype t_g = { K_STRUCT, "g", 2, g_slots, 0, 0, 0 };

/* A path from an object. */
static struct path f1( struct obj *o, int i )
{
	return path_field( path_obj( o ), i );
}

/* this's field i, and that field's field j. */
static struct path c1( int i )
{
	return path_field( path_ctx(), i );
}

static struct path c2( int i, int j )
{
	return path_field( path_field( path_ctx(), i ), j );
}

static void set_obj( struct model *m, struct path p, struct obj *o )
{
	path_set( m, &p, v_obj( o ) );
	obj_downref( m, o );
}

static void set_int( struct model *m, struct path p, long i )
{
	path_set( m, &p, v_int( i ) );
}

static void push_int( struct model *m, struct path p, long i )
{
	list_push_tail( m, &p, v_int( i ) );
}

static struct obj *new_list( struct model *m, const long *ints, int n )
{
	struct obj *l = list_new( m, &t_list_int );
	struct path lp = path_obj( l );
	int i;
	for ( i = 0; i < n; i++ )
		list_push_tail( m, &lp, v_int( ints[i] ) );
	return l;
}

/* Checks the parser's context after its finish, and lets the parser go. */
static void check_context( struct model *m, struct parser *p, const char *expect )
{
	struct obj *ctx = parser_context( m, p );
	CHECK_DUMP( m, v_obj( ctx ), expect );
	obj_downref( m, ctx );
}

static void done( struct model *m, struct parser *p, struct obj *c )
{
	obj_downref( m, &p->h );
	obj_downref( m, c );
	model_free( m );
}

static struct obj *new_ctx_s( struct model *m )
{
	struct obj *c = obj_new( m, &t_ctx_s );
	set_obj( m, f1( c, 0 ), obj_new( m, &t_s ) );
	return c;
}

/*
 * A write to a field or a variable, with a nil or replaced struct on its path,
 * or another value in its place.
 */

static void act_s_n( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	set_int( m, c2( 0, 0 ), 1 );
}

static const struct grammar g_s_n = { "s_n", .primary = { ['a'] = act_s_n } };

static void field_nil( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_s_n, c );
	struct path cs = f1( c, 0 );

	parser_send( m, p, "(a" );
	path_set( m, &cs, v_nil() );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, "ctx_s#1{S: s#2{N: 0}, N: 0}" );
	CHECK_PATH( m, cs, "nil" );
	done( m, p, c );
}

static void field_replaced( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_s_n, c );

	parser_send( m, p, "(a" );
	set_obj( m, f1( c, 0 ), obj_new( m, &t_s ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, "ctx_s#1{S: s#2{N: 0}, N: 0}" );
	done( m, p, c );
}

static void act_n( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	set_int( m, c1( 1 ), 1 );
}

static const struct grammar g_n = { "n", .primary = { ['a'] = act_n } };

static void field_value( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_n, c );

	parser_send( m, p, "(a" );
	set_int( m, f1( c, 1 ), 2 );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, "ctx_s#1{S: s#2{N: 0}, N: 0}" );
	CHECK_PATH( m, f1( c, 1 ), "2" );
	done( m, p, c );
}

/*
 * Globals: #714's rule stays.
 */

static void act_global_n( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	set_int( m, path_field( path_global(), 0 ), 1 );
}

static const struct grammar g_global_n = { "global_n", .primary = { ['a'] = act_global_n } };

static void global_change( int fence )
{
	struct model *m = model_new( &t_g, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_global_n, c );

	parser_send( m, p, "(a" );
	set_int( m, path_field( path_global(), 0 ), 2 );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	done( m, p, c );
}

/* X = global->L, then 1 onto X. */
static void act_global_take( struct model *m, struct parser *p, char tok )
{
	struct path gl = path_field( path_global(), 1 );
	struct value x = path_get( m, &gl );
	(void)p; (void)tok;
	push_int( m, path_obj( x.u.o ), 1 );
	value_release( m, x );
}

static const struct grammar g_global_take = { "global_take",
		.primary = { ['a'] = act_global_take } };

static void global_take( int fence )
{
	struct model *m = model_new( &t_g, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p;
	struct path gl = path_field( path_global(), 1 );

	set_obj( m, gl, list_new( m, &t_list_int ) );
	p = new_parser( m, &g_global_take, c );
	parser_send( m, p, "(a" );
	value_release( m, list_pop_tail( m, &gl ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	done( m, p, c );
}

/*
 * A tree write onto a nil or replaced tree, or one of another shape, or over
 * another value.
 */

static struct tree *new_pair( struct model *m )
{
	return tree_node( m, &t_pair, 2, tree_leaf( m, &t_leaf, "x" ),
			tree_leaf( m, &t_leaf, "y" ) );
}

static struct obj *new_ctx_t( struct model *m )
{
	struct obj *c = obj_new( m, &t_ctx_t );
	struct tree *t = new_pair( m );
	struct path ct = f1( c, 0 );
	path_set( m, &ct, v_tree( t ) );
	tree_downref( m, t );
	return c;
}

static void set_tree( struct model *m, struct path p, struct tree *t )
{
	path_set( m, &p, v_tree( t ) );
	tree_downref( m, t );
}

/* this->T kid 0 = leaf "z" */
static void act_kid( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	set_tree( m, path_kid( c1( 0 ), 0 ), tree_leaf( m, &t_leaf, "z" ) );
}

static const struct grammar g_kid = { "kid", .primary = { ['a'] = act_kid } };

static const char *ctx_t_before = "ctx_t#1{T: pair#2(leaf#3\"x\", leaf#4\"y\")[a0: nil]}";

static void tree_case( int fence, struct tree *outside )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_t( m );
	struct parser *p = new_parser( m, &g_kid, c );

	parser_send( m, p, "(a" );
	set_tree( m, f1( c, 0 ), outside == (struct tree*)1 ? new_pair( m ) :
			outside == (struct tree*)2 ? tree_leaf( m, &t_leaf, "w" ) : 0 );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, ctx_t_before );
	done( m, p, c );
}

static void tree_nil( int fence )
{
	tree_case( fence, 0 );
}

static void tree_replaced( int fence )
{
	tree_case( fence, (struct tree*)1 );
}

/* A leaf has no kids: the undo must not write past them. */
static void tree_shape( int fence )
{
	tree_case( fence, (struct tree*)2 );
}

/* this->T attr 0 = a pointer to a new s */
static void act_attr( struct model *m, struct parser *p, char tok )
{
	struct obj *x = obj_new( m, &t_s );
	(void)p; (void)tok;
	set_tree( m, path_attr( c1( 0 ), 0 ), tree_ptr( m, x ) );
	obj_downref( m, x );
}

static const struct grammar g_attr = { "attr", .primary = { ['a'] = act_attr } };

static void tree_attr_case( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_t( m );
	struct parser *p = new_parser( m, &g_attr, c );
	struct obj *x = obj_new( m, &t_s );

	parser_send( m, p, "(a" );
	set_tree( m, path_attr( f1( c, 0 ), 0 ), tree_ptr( m, x ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, ctx_t_before );
	obj_downref( m, x );
	done( m, p, c );
}

/*
 * A list's or a map's change undone onto a changed container (#683, #706,
 * #718).
 */

static struct obj *new_ctx_l( struct model *m, const long *ints, int n )
{
	struct obj *c = obj_new( m, &t_ctx_l );
	set_obj( m, f1( c, 0 ), new_list( m, ints, n ) );
	return c;
}

static void act_push( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	push_int( m, c1( 0 ), 1 );
}

static const struct grammar g_push = { "push", .primary = { ['a'] = act_push } };

static void list_push( int fence )
{
	static const long five[] = { 5 };
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_l( m, five, 1 );
	struct parser *p = new_parser( m, &g_push, c );
	struct path cl = f1( c, 0 );

	parser_send( m, p, "(a" );
	value_release( m, list_pop_tail( m, &cl ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, "ctx_l#1{L: list<int>#2[5]}" );
	CHECK_PATH( m, cl, "list<int>#1[]" );
	done( m, p, c );
}

static void act_pop( struct model *m, struct parser *p, char tok )
{
	struct path l = c1( 0 );
	(void)p; (void)tok;
	value_release( m, list_pop_head( m, &l ) );
}

static const struct grammar g_pop = { "pop", .primary = { ['a'] = act_pop } };

static void list_pop( int fence )
{
	static const long five_six[] = { 5, 6 };
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_l( m, five_six, 2 );
	struct parser *p = new_parser( m, &g_pop, c );
	struct path cl = f1( c, 0 );

	parser_send( m, p, "(a" );
	list_push_head( m, &cl, v_int( 7 ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, "ctx_l#1{L: list<int>#2[5, 6]}" );
	CHECK_PATH( m, cl, "list<int>#1[7, 5, 6]" );
	done( m, p, c );
}

static struct obj *new_ctx_m( struct model *m )
{
	struct obj *c = obj_new( m, &t_ctx_m );
	set_obj( m, f1( c, 0 ), map_new( m, &t_map_int ) );
	return c;
}

static void act_insert( struct model *m, struct parser *p, char tok )
{
	struct path mp = c1( 0 );
	(void)p; (void)tok;
	map_insert( m, &mp, 1, v_int( 10 ) );
}

static const struct grammar g_insert = { "insert", .primary = { ['a'] = act_insert } };

static void map_insert_case( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_m( m );
	struct parser *p = new_parser( m, &g_insert, c );
	struct path cm = f1( c, 0 );

	parser_send( m, p, "(a" );
	value_release( m, map_remove( m, &cm, 1 ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, "ctx_m#1{M: map<int,int>#2{}}" );
	done( m, p, c );
}

static void act_remove( struct model *m, struct parser *p, char tok )
{
	struct path mp = c1( 0 );
	(void)p; (void)tok;
	value_release( m, map_remove( m, &mp, 2 ) );
}

static const struct grammar g_remove = { "remove", .primary = { ['a'] = act_remove } };

/* The outside change is a set, which puts 2→21 in whether or not the key is
 * there. */
static void map_remove_case( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_m( m );
	struct path cm = f1( c, 0 );
	struct parser *p;

	map_insert( m, &cm, 2, v_int( 20 ) );
	p = new_parser( m, &g_remove, c );
	parser_send( m, p, "(a" );
	map_set( m, &cm, 2, v_int( 21 ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, "ctx_m#1{M: map<int,int>#2{2: 20}}" );
	CHECK_PATH( m, cm, "map<int,int>#1{2: 21}" );
	done( m, p, c );
}

/* Two parsers given one context object (#718). */
static void two_parsers( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_l( m, 0, 0 );
	struct parser *p1 = new_parser( m, &g_push, c );
	struct parser *p2 = new_parser( m, &g_push, c );

	parser_send( m, p1, "(a" );
	parser_send( m, p2, "a" );
	parser_send( m, p1, "!" );
	parser_finish( m, p1 );
	parser_finish( m, p2 );

	check_context( m, p1, "ctx_l#1{L: list<int>#2[]}" );
	check_context( m, p2, "ctx_l#1{L: list<int>#2[1]}" );
	CHECK_PATH( m, f1( c, 0 ), "list<int>#1[]" );
	obj_downref( m, &p2->h );
	done( m, p1, c );
}

/*
 * A send to a parser both sides reach (#368).
 */

static const struct grammar g_q = { .name = "q" };

/* this->Q gets "x". */
static void act_send_q( struct model *m, struct parser *p, char tok )
{
	struct path q = c1( 0 );
	struct value v = path_get( m, &q );
	(void)p; (void)tok;
	parser_send( m, (struct parser*)v.u.o, "x" );
	value_release( m, v );
}

static const struct grammar g_send_q = { "send_q", .primary = { ['a'] = act_send_q } };

static void send_shared( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_q );
	struct parser *q = new_parser( m, &g_q, 0 );
	struct parser *p;
	struct path cq = f1( c, 0 );

	path_set( m, &cq, v_obj( &q->h ) );
	p = new_parser( m, &g_send_q, c );
	parser_send( m, p, "(a" );
	parser_send( m, q, "y" );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	obj_downref( m, &q->h );
	done( m, p, c );
}

/* this->A's attr 0 gets "x". */
static void act_send_hidden( struct model *m, struct parser *p, char tok )
{
	struct path a = c1( 0 );
	struct value v = path_get( m, &a );
	(void)p; (void)tok;
	parser_send( m, (struct parser*)tree_ptr_get( tree_attr( v.u.t, 0 ) ), "x" );
	value_release( m, v );
}

static const struct grammar g_send_hidden = { "send_hidden",
		.primary = { ['a'] = act_send_hidden } };

/* The parser is in a pointer tree under an any, which hides it from the
 * declared types. */
static void send_hidden( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_any );
	struct parser *q = new_parser( m, &g_q, 0 );
	struct tree *t = tree_leaf( m, &t_qtree, 0 );
	struct tree *ptr = tree_ptr( m, &q->h );
	struct parser *p;

	tree_set_attr( m, t, 0, ptr );
	tree_downref( m, ptr );
	set_tree( m, f1( c, 0 ), t );

	p = new_parser( m, &g_send_hidden, c );
	parser_send( m, p, "(a" );
	parser_send( m, q, "y" );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	obj_downref( m, &q->h );
	done( m, p, c );
}

/*
 * A push onto the parser's input through its gets().
 */

static void act_push_input( struct model *m, struct parser *p, char tok )
{
	(void)tok;
	input_push( m, &p->input->h, "b" );
}

static const struct grammar g_push_input = { "push_input",
		.primary = { ['a'] = act_push_input } };

static void gets_push( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct parser *p = new_parser( m, &g_push_input, c );
	struct obj *in;

	parser_send( m, p, "(a" );
	in = parser_gets( m, p );
	input_push( m, in, "c" );
	obj_downref( m, in );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	done( m, p, c );
}

/*
 * Dropping the last reference to a struct the undo will put back.
 */

static void act_new_s( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	set_obj( m, c1( 0 ), obj_new( m, &t_s ) );
}

static const struct grammar g_new_s = { "new_s", .primary = { ['a'] = act_new_s } };

static void drop_last_ref( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_s );
	struct obj *x = obj_new( m, &t_s );
	struct weak *w = weak_new( m, x );
	struct parser *p;
	struct path cs = f1( c, 0 );
	struct value v;
	struct obj *ctx;

	path_set( m, &cs, v_obj( x ) );
	p = new_parser( m, &g_new_s, c );
	parser_send( m, p, "(a" );

	/* The case's X goes. With the fence, C->S holds it; without it, the
	 * action took it out of C->S, and the record holds it. */
	obj_downref( m, x );
	CHECK( weak_get( w ) == x );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	v = path_get( m, &cs );
	CHECK( v.u.o == x && weak_get( w ) == x );
	value_release( m, v );

	ctx = parser_context( m, p );
	cs = f1( ctx, 0 );
	v = path_get( m, &cs );
	CHECK( fence ? v.u.o != x : v.u.o == x );
	value_release( m, v );
	obj_downref( m, ctx );

	weak_free( m, w );
	done( m, p, c );
}

/*
 * A parse's later item running code.
 */

static void act_log_n( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	set_int( m, c1( 1 ), 1 );
	model_log( m, "action a" );
}

static const struct grammar g_log_n = { "log_n", .primary = { ['a'] = act_log_n } };

/* The item's code: C->N = 2. */
static char *item_f( struct model *m, void *arg )
{
	set_int( m, f1( arg, 1 ), 2 );
	model_log( m, "item f" );
	return strdup( "" );
}

static void parse_item( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_s( m );
	struct item items[] = { { "(a", 0, 0 }, { 0, item_f, c }, { "!", 0, 0 } };

	model_parse( m, &g_log_n, c, items, 3 );
	CHECK_LOG( m, "item f; action a" );
	CHECK_PATH( m, f1( c, 1 ), "2" );
	obj_downref( m, c );
	model_free( m );
}

/*
 * An action keeping its object's data while it lends the object to a nested
 * parser (#785).
 */

static void act_inner_push( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	push_int( m, c1( 0 ), 1 );
}

static const struct grammar g_inner_push = { "inner_push",
		.primary = { ['a'] = act_inner_push } };

/* B = new box, B->L = this->L, Q = new parser( this ), and the pop of B->L
 * between the sends to Q. */
static void act_lend( struct model *m, struct parser *p, char tok )
{
	struct obj *b = obj_new( m, &t_box );
	struct path l = c1( 0 ), bl = f1( b, 0 ), self = path_ctx();
	struct value v = path_get( m, &l );
	struct value this;
	struct parser *q;
	(void)p; (void)tok;

	path_set( m, &bl, v );
	value_release( m, v );

	this = path_get( m, &self );
	q = new_parser( m, &g_inner_push, this.u.o );
	value_release( m, this );

	parser_send( m, q, "(a" );
	value_release( m, list_pop_tail( m, &bl ) );
	parser_send( m, q, "!" );
	parser_finish( m, q );
	check_context( m, q, "ctx_l#1{L: list<int>#2[5]}" );

	obj_downref( m, &q->h );
	obj_downref( m, b );
}

static const struct grammar g_lend = { "lend", .primary = { ['g'] = act_lend } };

static void nested_lend( int fence )
{
	static const long five[] = { 5 };
	static const struct item items[] = { { "g", 0, 0 } };
	struct model *m = model_new( 0, fence );
	struct obj *c = new_ctx_l( m, five, 1 );

	model_parse( m, &g_lend, c, items, 1 );
	CHECK_PATH( m, f1( c, 0 ), "list<int>#1[]" );
	obj_downref( m, c );
	model_free( m );
}

/*
 * Streams are shared across the fence.
 */

static struct obj *new_ctx_st( struct model *m, struct obj **s )
{
	struct obj *c = obj_new( m, &t_ctx_st );
	struct path cs = f1( c, 0 );
	*s = stream_new( m, "0123456789" );
	path_set( m, &cs, v_obj( *s ) );
	return c;
}

static void act_pull( struct model *m, struct parser *p, char tok )
{
	struct path s = c1( 0 );
	(void)p; (void)tok;
	free( stream_pull( m, &s, 2 ) );
}

static const struct grammar g_pull = { "pull", .primary = { ['a'] = act_pull } };

static void stream_pull_case( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *s, *c = new_ctx_st( m, &s );
	struct parser *p = new_parser( m, &g_pull, c );
	struct path cs = f1( c, 0 );

	parser_send( m, p, "(a" );
	free( stream_pull( m, &cs, 2 ) );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	obj_downref( m, s );
	done( m, p, c );
}

static void act_write( struct model *m, struct parser *p, char tok )
{
	struct path s = c1( 0 );
	(void)p; (void)tok;
	stream_write( m, &s, "p" );
}

static const struct grammar g_write = { "write", .primary = { ['a'] = act_write } };

/* What goes to a stream is never undone, so sharing it changes nothing the
 * parser backs up over. */
static void stream_write_case( int fence )
{
	struct model *m = model_new( 0, fence );
	struct obj *s, *c = new_ctx_st( m, &s );
	struct parser *p = new_parser( m, &g_write, c );
	struct path cs = f1( c, 0 );
	struct obj *ctx;
	struct value v;

	parser_send( m, p, "(a" );
	stream_write( m, &cs, "o" );
	parser_send( m, p, "!" );
	parser_finish( m, p );
	CHECK( strcmp( stream_output( s ), "po" ) == 0 );

	ctx = parser_context( m, p );
	cs = f1( ctx, 0 );
	v = path_get( m, &cs );
	CHECK( v.u.o == s );
	value_release( m, v );
	obj_downref( m, ctx );

	obj_downref( m, s );
	done( m, p, c );
}

/*
 * A correct program backs up without a stop: every kind of record, undone.
 */

/* ctx_all { S: s, W: weak<s>, T: pair, L: list<int>, M: map<int,int>,
 * St: stream, N: int } */
static const struct slot ctx_all_slots[] = {
	{ "S", &t_s, 0 }, { "W", &t_s, 1 }, { "T", &t_pair, 0 }, { "L", &t_list_int, 0 },
	{ "M", &t_map_int, 0 }, { "St", &t_stream, 0 }, { "N", &t_int, 0 }
};
static const struct mtype t_ctx_all = { K_STRUCT, "ctx_all", 7, ctx_all_slots, 0, 0, 0 };

static void act_x_n( struct model *m, struct parser *p, char tok )
{
	(void)p; (void)tok;
	set_int( m, c1( 6 ), 7 );
}

static const struct grammar g_x_n = { "x_n", .primary = { ['x'] = act_x_n } };

/* Every kind of change, in one action. */
static void act_all( struct model *m, struct parser *p, char tok )
{
	static const struct item items[] = { { "x", 0, 0 } };
	struct path w = c1( 1 ), l = c1( 3 ), mp = c1( 4 ), st = c1( 5 ), self = path_ctx();
	struct parser *q = new_parser( m, &g_q, 0 );
	struct obj *x = obj_new( m, &t_s );
	struct value this;
	(void)tok;

	set_int( m, c1( 6 ), 5 );
	path_set( m, &w, v_nil() );
	set_tree( m, path_kid( c1( 2 ), 0 ), tree_leaf( m, &t_leaf, "z" ) );
	set_tree( m, path_attr( c1( 2 ), 0 ), tree_ptr( m, x ) );
	obj_downref( m, x );

	push_int( m, l, 3 );
	value_release( m, list_pop_head( m, &l ) );
	map_insert( m, &mp, 3, v_int( 30 ) );
	map_set( m, &mp, 1, v_int( 11 ) );
	value_release( m, map_remove( m, &mp, 2 ) );

	parser_send( m, q, "x" );
	parser_finish( m, q );
	obj_downref( m, &q->h );

	input_push( m, &p->input->h, "q" );
	free( input_pull( m, &p->input->h, 1 ) );
	free( stream_pull( m, &st, 1 ) );

	this = path_get( m, &self );
	model_parse( m, &g_x_n, this.u.o, items, 1 );
	value_release( m, this );
}

static const struct grammar g_all = { "all", .primary = { ['a'] = act_all } };

static void clean_backup( int fence )
{
	static const long one_two[] = { 1, 2 };
	struct model *m = model_new( 0, fence );
	struct obj *c = obj_new( m, &t_ctx_all );
	struct obj *x = obj_new( m, &t_s );
	struct obj *st = stream_new( m, "abc" );
	struct path cs = f1( c, 0 ), cw = f1( c, 1 ), cm = f1( c, 4 );
	struct parser *p;
	char *before;

	path_set( m, &cs, v_obj( x ) );
	path_set( m, &cw, v_obj( x ) );
	obj_downref( m, x );
	set_tree( m, f1( c, 2 ), new_pair( m ) );
	set_obj( m, f1( c, 3 ), new_list( m, one_two, 2 ) );
	set_obj( m, cm, map_new( m, &t_map_int ) );
	map_insert( m, &cm, 1, v_int( 10 ) );
	map_insert( m, &cm, 2, v_int( 20 ) );
	set_obj( m, f1( c, 5 ), st );

	before = obj_dump( m, c );
	p = new_parser( m, &g_all, c );
	parser_send( m, p, "(a" );
	parser_send( m, p, "!" );
	parser_finish( m, p );

	check_context( m, p, before );
	CHECK_DUMP( m, v_obj( c ), before );
	free( before );
	done( m, p, c );
}

#define BOTH( name, fn, fence, off ) { "interfere", name, fn, M_BOTH, fence, off, 0 }

const struct tcase interfere_cases[] = {
	BOTH( "field_nil", field_nil, EXPECT_OK,
			EXPECT_FATAL( "backing up found nil on its write's path" ) ),
	BOTH( "field_replaced", field_replaced, EXPECT_OK,
			EXPECT_FATAL( "backing up found another object on its write's path" ) ),
	BOTH( "field_value", field_value, EXPECT_OK,
			EXPECT_FATAL( "backing up found a value it didn't write" ) ),
	BOTH( "global_change", global_change,
			EXPECT_REFUSED( "a new parser's action changes a global" ),
			EXPECT_FATAL( "backing up found a value it didn't write" ) ),
	BOTH( "global_take", global_take,
			EXPECT_REFUSED( "a new parser's action takes a reference out of a global" ),
			EXPECT_FATAL( "backing up found a list or map changed since" ) ),
	BOTH( "tree_nil", tree_nil, EXPECT_OK,
			EXPECT_FATAL( "backing up found nil on its write's path" ) ),
	BOTH( "tree_replaced", tree_replaced, EXPECT_OK,
			EXPECT_FATAL( "backing up found another object on its write's path" ) ),
	BOTH( "tree_shape", tree_shape, EXPECT_OK,
			EXPECT_FATAL( "backing up found another object on its write's path" ) ),
	BOTH( "tree_attr", tree_attr_case, EXPECT_OK,
			EXPECT_FATAL( "backing up found a value it didn't write" ) ),
	BOTH( "list_push", list_push, EXPECT_OK,
			EXPECT_FATAL( "backing up found a list or map changed since" ) ),
	BOTH( "list_pop", list_pop, EXPECT_OK,
			EXPECT_FATAL( "backing up found a list or map changed since" ) ),
	BOTH( "map_insert", map_insert_case, EXPECT_OK,
			EXPECT_FATAL( "backing up found a list or map changed since" ) ),
	BOTH( "map_remove", map_remove_case, EXPECT_OK,
			EXPECT_FATAL( "backing up found a list or map changed since" ) ),
	BOTH( "two_parsers", two_parsers, EXPECT_OK,
			EXPECT_FATAL( "backing up found a list or map changed since" ) ),
	BOTH( "send_shared", send_shared,
			EXPECT_REFUSED( "a new parser's context can hold a parser" ),
			EXPECT_FATAL( "backing up found a parser sent to since" ) ),
	BOTH( "send_hidden", send_hidden,
			EXPECT_FATAL( "the context given to a new parser reaches a parser" ),
			EXPECT_FATAL( "backing up found a parser sent to since" ) ),
	BOTH( "gets_push", gets_push,
			EXPECT_FATAL( "backing up found the input changed since" ),
			EXPECT_FATAL( "backing up found the input changed since" ) ),
	BOTH( "drop_last_ref", drop_last_ref, EXPECT_OK, EXPECT_OK ),
	BOTH( "parse_item", parse_item, EXPECT_OK,
			EXPECT_FATAL( "backing up found a value it didn't write" ) ),
	BOTH( "nested_lend", nested_lend, EXPECT_OK,
			EXPECT_FATAL( "backing up found a list or map changed since" ) ),
	BOTH( "stream_pull", stream_pull_case,
			EXPECT_FATAL( "backing up found the stream pulled from since" ),
			EXPECT_FATAL( "backing up found the stream pulled from since" ) ),
	BOTH( "stream_write", stream_write_case, EXPECT_OK, EXPECT_OK ),
	BOTH( "clean_backup", clean_backup, EXPECT_OK, EXPECT_OK ),
	{ 0 }
};
