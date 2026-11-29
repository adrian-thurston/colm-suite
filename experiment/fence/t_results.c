/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * Results come out after a final finish() (theory 4): the program reads the
 * parser's context through it then, and a send, a push onto its input or a
 * second finish() after it stops the program (#439).
 */

#include "test.h"

static const struct slot s_slots[] = { { "N", &t_int, 0 } };
static const struct mtype t_s = { K_STRUCT, "s", 1, s_slots, 0, 0, 0 };
static const struct slot ctx_s_slots[] = { { "S", &t_s, 0 }, { "N", &t_int, 0 } };
static const struct mtype t_ctx_s = { K_STRUCT, "ctx_s", 2, ctx_s_slots, 0, 0, 0 };

/* this->N = 1, this->S->N = 9 */
static void act_set( struct model *m, struct parser *p, char tok )
{
	struct path n = path_field( path_ctx(), 1 );
	struct path sn = path_field( path_field( path_ctx(), 0 ), 0 );
	(void)p; (void)tok;
	path_set( m, &n, v_int( 1 ) );
	path_set( m, &sn, v_int( 9 ) );
}

static const struct grammar g_set = { "set", .primary = { ['a'] = act_set } };

static struct model *m;
static struct obj *c;
static struct parser *p;

static void setup( int fence )
{
	struct obj *x;
	struct path s;

	m = model_new( 0, fence );
	c = obj_new( m, &t_ctx_s );
	x = obj_new( m, &t_s );
	s = path_field( path_obj( c ), 0 );
	path_set( m, &s, v_obj( x ) );
	obj_downref( m, x );
	p = new_parser( m, &g_set, c );
	parser_send( m, p, "a" );
}

static void done( void )
{
	obj_downref( m, &p->h );
	obj_downref( m, c );
	model_free( m );
}

/* After finish(), the parser's context is the copy with the actions' changes,
 * and the object it was given is as it was. */
static void result_context( int fence )
{
	struct obj *ctx;

	setup( fence );
	parser_finish( m, p );
	ctx = parser_context( m, p );
	CHECK_DUMP( m, v_obj( ctx ), "ctx_s#1{S: s#2{N: 9}, N: 1}" );
	CHECK_DUMP( m, v_obj( c ), "ctx_s#1{S: s#2{N: 0}, N: 0}" );
	obj_downref( m, ctx );
	done();
}

static void result_early( int fence )
{
	setup( fence );
	obj_downref( m, parser_context( m, p ) );
	done();
}

static void result_send_after( int fence )
{
	setup( fence );
	parser_finish( m, p );
	parser_send( m, p, "a" );
	done();
}

static void result_finish_twice( int fence )
{
	setup( fence );
	parser_finish( m, p );
	parser_finish( m, p );
	done();
}

static void result_push_after( int fence )
{
	struct obj *in;

	setup( fence );
	in = parser_gets( m, p );
	parser_finish( m, p );
	input_push( m, in, "x" );
	obj_downref( m, in );
	done();
}

#define FENCE( name, fn, expect ) { "results", name, fn, M_FENCE, expect, EXPECT_OK, 0 }

const struct tcase results_cases[] = {
	FENCE( "result_context", result_context, EXPECT_OK ),
	FENCE( "result_early", result_early,
			EXPECT_FATAL( "reading a parser's context before its finish()" ) ),
	FENCE( "result_send_after", result_send_after,
			EXPECT_FATAL( "send to a finished parser" ) ),
	FENCE( "result_finish_twice", result_finish_twice,
			EXPECT_FATAL( "finish of a finished parser" ) ),
	FENCE( "result_push_after", result_push_after,
			EXPECT_FATAL( "push onto the input of a finished parser" ) ),
	{ 0 }
};
