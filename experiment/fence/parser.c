/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * Inputs, streams, and the model parser: no grammar or LR tables, only a
 * context, actions that change it, points it can back up to, and a step count.
 * Each character of its input is a token, and a step.
 */

#include <stdlib.h>
#include <string.h>

#include "model.h"

/*
 * Text that grows at both ends.
 */

static void tb_init( struct model *m, struct tbuf *b )
{
	b->cap = 16;
	b->data = buf_new( m, b->cap + 1 );
	b->start = b->cap / 2;
	b->len = 0;
}

/* Makes room for front characters before the text and back after it. */
static void tb_reserve( struct model *m, struct tbuf *b, size_t front, size_t back )
{
	size_t cap, start;
	char *data;

	if ( b->start >= front && b->start + b->len + back <= b->cap )
		return;

	cap = ( b->len + front + back ) * 2 + 16;
	start = front + ( cap - b->len - front - back ) / 2;
	data = buf_new( m, cap + 1 );
	memcpy( data + start, b->data + b->start, b->len );
	buf_free( m, b->data );
	b->data = data;
	b->cap = cap;
	b->start = start;
	b->data[b->start + b->len] = 0;
}

static void tb_append( struct model *m, struct tbuf *b, const char *text, size_t n )
{
	tb_reserve( m, b, 0, n );
	memcpy( b->data + b->start + b->len, text, n );
	b->len += n;
	b->data[b->start + b->len] = 0;
}

void tb_prepend( struct model *m, struct tbuf *b, const char *text, size_t n )
{
	tb_reserve( m, b, n, 0 );
	b->start -= n;
	memcpy( b->data + b->start, text, n );
	b->len += n;
}

/* Takes n characters off the front, into dest if it is given. */
void tb_take_front( struct model *m, struct tbuf *b, char *dest, size_t n )
{
	if ( n > b->len )
		model_bug( m, "taking %zu characters from %zu", n, b->len );
	if ( dest != 0 )
		memcpy( dest, b->data + b->start, n );
	b->start += n;
	b->len -= n;
}

void tb_take_back( struct model *m, struct tbuf *b, size_t n )
{
	if ( n > b->len )
		model_bug( m, "taking %zu characters from %zu", n, b->len );
	b->len -= n;
	b->data[b->start + b->len] = 0;
}

static char *buf_strdup( struct model *m, const char *text, size_t n )
{
	char *b = buf_new( m, n + 1 );
	memcpy( b, text, n );
	return b;
}

/*
 * Streams. What is pulled from one in an action is put back when the parser
 * backs up, as colm's IN_STREAM_PULL_BKT does. What is written to one never
 * is.
 */

struct obj *stream_new( struct model *m, const char *text )
{
	struct stream *s = (struct stream*)obj_alloc( m, K_STREAM, &t_stream,
			sizeof(struct stream) );
	tb_init( m, &s->rest );
	tb_init( m, &s->out );
	tb_append( m, &s->rest, text, strlen( text ) );
	return &s->h;
}

/* Returns what it pulled, malloc'd. */
char *stream_pull( struct model *m, const struct path *p, long n )
{
	unsigned long fp[PATH_STEPS];
	struct stream *s = (struct stream*)walk_obj( m, p, K_STREAM,
			"pull from a nil stream", fp, 1 );
	char *text;

	if ( n < 0 )
		model_bug( m, "a pull of a negative length" );
	if ( (size_t)n > s->rest.len )
		model_stop( m, "pull past the end of the stream" );

	text = malloc( n + 1 );
	tb_take_front( m, &s->rest, text, n );
	text[n] = 0;
	s->pulls += 1;

	if ( m->running != 0 ) {
		struct record *r = record_new( m, R_STREAM_PULL );
		record_path( m, r, p, fp, p->nsteps );
		r->text = buf_strdup( m, text, n );
		r->len = n;
		r->before = s->pulls - 1;
		r->after = s->pulls;
	}
	return text;
}

/* What goes to a stream isn't undone, so #714's rule lets what a new parser
 * runs send to a stream a global holds (its requirement 6). */
void stream_write( struct model *m, const struct path *p, const char *text )
{
	struct stream *s = (struct stream*)walk_obj( m, p, K_STREAM,
			"write to a nil stream", 0, 0 );
	tb_append( m, &s->out, text, strlen( text ) );
}

const char *stream_rest( struct obj *s )
{
	struct stream *st = (struct stream*)s;
	return st->rest.data + st->rest.start;
}

const char *stream_output( struct obj *s )
{
	struct stream *st = (struct stream*)s;
	return st->out.data + st->out.start;
}

void stream_teardown( struct model *m, struct stream *s )
{
	buf_free( m, s->rest.data );
	buf_free( m, s->out.data );
	s->rest.data = s->out.data = 0;
}

/*
 * Inputs.
 */

static struct input *as_input( struct model *m, struct obj *o, const char *nil_msg )
{
	if ( o == 0 )
		model_stop( m, "%s", nil_msg );
	alloc_check( m, o );
	if ( o->a.kind != K_INPUT )
		model_bug( m, "an input call on a %s", kind_name( o->a.kind ) );
	return (struct input*)o;
}

/* A push onto an input, by a token action of its own parser, or by any code
 * that has it from parser_gets(). */
void input_push( struct model *m, struct obj *o, const char *text )
{
	struct input *in = as_input( m, o, "push onto a nil input" );
	size_t n = strlen( text );

	/* Theory 4: nothing goes into a parser after its finish(). */
	if ( in->owner != 0 && in->owner->finished )
		model_stop( m, "push onto the input of a finished parser" );

	tb_prepend( m, &in->text, text, n );
	in->front += 1;

	if ( m->running != 0 ) {
		struct record *r = record_new( m, R_INPUT_PUSH );
		obj_upref( m, o );
		r->held = o;
		r->len = n;
		r->before = in->front - 1;
		r->after = in->front;
	}
}

/* Returns what it pulled, malloc'd. */
char *input_pull( struct model *m, struct obj *o, long n )
{
	struct input *in = as_input( m, o, "pull from a nil input" );
	char *text;

	if ( in->owner != 0 && in->owner->finished )
		model_stop( m, "pull from the input of a finished parser" );
	if ( n < 0 )
		model_bug( m, "a pull of a negative length" );
	if ( (size_t)n > in->text.len )
		model_stop( m, "pull past the end of the input" );

	text = malloc( n + 1 );
	tb_take_front( m, &in->text, text, n );
	text[n] = 0;
	in->front += 1;

	if ( m->running != 0 ) {
		struct record *r = record_new( m, R_INPUT_PULL );
		obj_upref( m, o );
		r->held = o;
		r->text = buf_strdup( m, text, n );
		r->len = n;
		r->before = in->front - 1;
		r->after = in->front;
	}
	return text;
}

void input_teardown( struct model *m, struct input *in )
{
	buf_free( m, in->text.data );
	in->text.data = 0;
}

/*
 * The model parser.
 */

/* Takes the caller's reference to ctx. */
static struct parser *parser_make( struct model *m, const struct grammar *g,
		struct obj *ctx, int restartable )
{
	struct parser *p = (struct parser*)obj_alloc( m, K_PARSER, &t_parser,
			sizeof(struct parser) );
	struct input *in = (struct input*)obj_alloc( m, K_INPUT, &t_input,
			sizeof(struct input) );

	tb_init( m, &in->text );
	in->owner = p;
	p->g = g;
	p->ctx = ctx;
	p->input = in;
	p->restartable = restartable;
	return p;
}

/* A parser's context, its input, and its blocks and records. */
void parser_teardown( struct model *m, struct parser *p )
{
	struct block *b = p->first;

	obj_downref( m, p->ctx );
	p->ctx = 0;

	/* At exit, the input may have been freed first. */
	if ( !m->clearing_heap )
		p->input->owner = 0;
	obj_downref( m, &p->input->h );
	p->input = 0;

	while ( b != 0 ) {
		struct block *next = b->next;
		block_release( m, b );
		model_release( m, b );
		b = next;
	}
	p->first = p->last = 0;
}

static struct block *block_new( struct model *m, struct parser *p )
{
	struct block *b = model_alloc( m, K_BLOCK, sizeof(struct block) );
	p->steps += 1;
	b->step = p->steps;
	b->prev = p->last;
	if ( p->last != 0 )
		p->last->next = b;
	else
		p->first = b;
	p->last = b;
	return b;
}

/* Undoes blocks, last first, until the parser is back at step n. */
void backup_to( struct model *m, struct parser *p, long n )
{
	while ( p->steps > n ) {
		struct block *b = p->last;
		block_undo( m, p, b );
		p->last = b->prev;
		if ( p->last != 0 )
			p->last->next = 0;
		else
			p->first = 0;
		model_release( m, b );
		p->steps -= 1;
	}
}

static int on_running_chain( struct model *m, struct parser *p )
{
	struct parser *r;
	for ( r = m->running; r != 0; r = r->caller ) {
		if ( r == p )
			return 1;
	}
	return 0;
}

/* Opening and closing a point are recorded too, so that backing up past them
 * puts the point stack back. */
static void point_open( struct model *m, struct parser *p, struct block *b )
{
	struct record *r;
	if ( p->npoints == MAX_POINTS )
		model_bug( m, "more than %d points open", MAX_POINTS );
	p->points[p->npoints].steps = p->steps;
	p->points[p->npoints].alt = 0;
	p->npoints += 1;
	r = record_in( m, b, R_POINT );
	r->op = OP_OPEN;
}

static void point_close( struct model *m, struct parser *p, struct block *b )
{
	struct record *r = record_in( m, b, R_POINT );
	r->op = OP_CLOSE;
	r->points = buf_new( m, sizeof(struct point) );
	r->points[0] = p->points[--p->npoints];
	r->npoints = 1;
}

static void step( struct model *m, struct parser *p, struct block *b, char c )
{
	struct point *top = p->npoints > 0 ? &p->points[p->npoints - 1] : 0;
	unsigned char u = (unsigned char)c;
	action_fn fn;

	switch ( c ) {
	case '(':
		point_open( m, p, b );
		break;
	case ')':
		if ( top == 0 )
			model_bug( m, "a ')' with no '('" );
		point_close( m, p, b );
		break;
	case '!':
		if ( top == 0 )
			model_bug( m, "a '!' with no '('" );
		if ( !top->alt ) {
			/* Back up over every step since the point, this one's
			 * included, which puts their text back on the input, then
			 * take it again on the alternative path. */
			int n = p->npoints;
			backup_to( m, p, top->steps );
			if ( p->npoints != n )
				model_bug( m, "backing up lost its point" );
			p->points[n - 1].alt = 1;
		}
		else {
			point_close( m, p, b );
		}
		break;
	default:
		if ( u >= 128 )
			model_bug( m, "a token that isn't ASCII" );
		fn = top != 0 && top->alt ? p->g->alt[u] : p->g->primary[u];
		if ( fn != 0 ) {
			struct parser *saved = m->running;
			m->running = p;
			fn( m, p, c );
			m->running = saved;
		}
		break;
	}
}

/* Each step reads one character, in a block of its own that holds its
 * R_CONSUME, until the input is empty. */
static void run_steps( struct model *m, struct parser *p )
{
	while ( p->input->text.len > 0 ) {
		struct block *b;
		struct record *r;
		char c;

		tb_take_front( m, &p->input->text, &c, 1 );
		p->input->front += 1;

		b = block_new( m, p );
		r = record_in( m, b, R_CONSUME );
		r->text = buf_strdup( m, &c, 1 );
		r->len = 1;
		r->before = p->input->front - 1;
		r->after = p->input->front;

		step( m, p, b, c );
	}
}

static void send_steps( struct model *m, struct parser *p, const char *text )
{
	p->caller = m->running;
	tb_append( m, &p->input->text, text, strlen( text ) );
	run_steps( m, p );
}

static void finish_steps( struct model *m, struct parser *p )
{
	struct block *b = block_new( m, p );
	struct record *r = record_in( m, b, R_FINISHED );

	if ( p->npoints > 0 ) {
		r->points = buf_new( m, p->npoints * sizeof(struct point) );
		memcpy( r->points, p->points, p->npoints * sizeof(struct point) );
	}
	r->npoints = p->npoints;
	p->npoints = 0;
	p->finished = 1;
}

/* A restartable parser. With the fence on, its context is a deep copy of what
 * it is given (theory 2). With it off, it is the object itself, as on main. */
struct parser *new_parser( struct model *m, const struct grammar *g, struct obj *ctx )
{
	struct obj *c;
	if ( m->fence )
		c = fence_copy( m, ctx );
	else {
		obj_upref( m, ctx );
		c = ctx;
	}
	return parser_make( m, g, c, 1 );
}

/* Whether a new parser is on the running chain: its own actions, or a parse
 * one of them started. */
int under_new_parser( struct model *m )
{
	struct parser *r;
	for ( r = m->running; r != 0; r = r->caller ) {
		if ( r->restartable )
			return 1;
	}
	return 0;
}

void parser_send( struct model *m, struct parser *p, const char *text )
{
	long before;

	if ( p == 0 )
		model_stop( m, "send to a nil parser" );
	alloc_check( m, p );

	/* Theory 4. */
	if ( p->finished )
		model_stop( m, "send to a finished parser" );
	if ( on_running_chain( m, p ) )
		model_stop( m, "send to a parser whose action is running" );

	before = p->steps;
	send_steps( m, p, text );

	/* The record holds the parser it sent to (backing-up rule 1). */
	if ( m->running != 0 ) {
		struct record *r = record_new( m, R_SEND );
		obj_upref( m, &p->h );
		r->held = &p->h;
		r->before = before;
		r->after = p->steps;
		r->len = strlen( text );
	}
}

void parser_finish( struct model *m, struct parser *p )
{
	long before;

	if ( p == 0 )
		model_stop( m, "finish of a nil parser" );
	alloc_check( m, p );

	/* Theory 4. */
	if ( p->finished )
		model_stop( m, "finish of a finished parser" );
	if ( on_running_chain( m, p ) )
		model_stop( m, "finish of a parser whose action is running" );

	before = p->steps;
	finish_steps( m, p );

	if ( m->running != 0 ) {
		struct record *r = record_new( m, R_FINISH );
		obj_upref( m, &p->h );
		r->held = &p->h;
		r->before = before;
		r->after = p->steps;
	}
}

/* Theory 4: the program reads the parser's context through it after
 * finish(). */
struct obj *parser_context( struct model *m, struct parser *p )
{
	if ( p == 0 )
		model_stop( m, "reading the context of a nil parser" );
	alloc_check( m, p );
	if ( m->fence && !p->finished )
		model_stop( m, "reading a parser's context before its finish()" );
	obj_upref( m, p->ctx );
	return p->ctx;
}

/* As colm's P->gets(). Nothing limits it before finish(). */
struct obj *parser_gets( struct model *m, struct parser *p )
{
	if ( p == 0 )
		model_stop( m, "getting the input of a nil parser" );
	alloc_check( m, p );
	obj_upref( m, &p->input->h );
	return &p->input->h;
}

static char *item_text( struct model *m, const struct item *it )
{
	if ( it->fn != 0 ) {
		char *t = it->fn( m, it->arg );
		char *b = buf_strdup( m, t, strlen( t ) );
		free( t );
		return b;
	}
	return buf_strdup( m, it->text, strlen( it->text ) );
}

/* A plain parse, given the object itself (theory 3). With the fence on, it
 * evaluates every item, left to right, before its first send, so no code runs
 * while it can back up (theory 1). With it off, each item is evaluated before
 * its own send, as main does. */
void model_parse( struct model *m, const struct grammar *g, struct obj *ctx,
		const struct item *items, int n )
{
	struct parser *p;
	int i;

	if ( m->fence ) {
		char **texts = buf_new( m, ( n > 0 ? n : 1 ) * sizeof(char*) );
		for ( i = 0; i < n; i++ )
			texts[i] = item_text( m, &items[i] );

		obj_upref( m, ctx );
		p = parser_make( m, g, ctx, 0 );
		for ( i = 0; i < n; i++ ) {
			send_steps( m, p, texts[i] );
			buf_free( m, texts[i] );
		}
		buf_free( m, texts );
	}
	else {
		obj_upref( m, ctx );
		p = parser_make( m, g, ctx, 0 );
		for ( i = 0; i < n; i++ ) {
			char *text = item_text( m, &items[i] );
			send_steps( m, p, text );
			buf_free( m, text );
		}
	}
	finish_steps( m, p );

	/* In an action, the record holds the parse, which is undone only with the
	 * action (theory 1). Outside any action, it is released here. */
	if ( m->running != 0 ) {
		struct record *r = record_new( m, R_PARSE );
		r->held = &p->h;
		r->after = p->steps;
	}
	else {
		obj_downref( m, &p->h );
	}
}
