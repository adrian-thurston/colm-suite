/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * The undo log: a parser's blocks, one a step, each holding its records in
 * order. Records hold what struct-lifetime-backing-up.md says they hold, and
 * each keeps theory item 6's fingerprint, which its undo checks before it
 * changes anything: an undo that finds something else stops cleanly, through
 * model_stop(), never crashes or corrupts.
 */

#include <stdlib.h>
#include <string.h>

#include "model.h"

/* A record in block b. */
struct record *record_in( struct model *m, struct block *b, enum rkind kind )
{
	struct record *r = model_alloc( m, K_RECORD, sizeof(struct record) );
	r->kind = kind;
	r->prev = b->last;
	if ( b->last != 0 )
		b->last->next = r;
	else
		b->first = r;
	b->last = r;
	return r;
}

/* A record of the running action's change, in its parser's current block. */
struct record *record_new( struct model *m, enum rkind kind )
{
	if ( m->running == 0 || m->running->last == 0 )
		model_bug( m, "a record with no action running" );
	return record_in( m, m->running->last, kind );
}

/* The path a change went through, and what each of its first nfp steps
 * reached. The record holds an R_OBJ root, the struct the write goes through,
 * which nothing else is sure to hold (backing-up rule 1). It holds nothing for
 * the context or the global, which their holders keep (rule 2). */
void record_path( struct model *m, struct record *r, const struct path *p,
		const unsigned long *fp, int nfp )
{
	r->path = *p;
	if ( nfp > 0 )
		memcpy( r->fp, fp, nfp * sizeof(unsigned long) );
	if ( p->root == R_OBJ )
		obj_upref( m, p->obj );
}

static void record_free( struct model *m, struct record *r )
{
	buf_free( m, r->text );
	buf_free( m, r->points );
	model_release( m, r );
}

/* Whether the record holds an R_OBJ root: a change through a path. */
static int holds_root( const struct record *r )
{
	return r->path.root == R_OBJ && ( r->kind == R_SET || r->kind == R_SET_WEAK ||
			r->kind == R_LIST || r->kind == R_MAP || r->kind == R_STREAM_PULL );
}

static int vfp_equal( struct vfp a, struct vfp b )
{
	return a.tag == b.tag && a.i == b.i && a.serial == b.serial;
}

/* The object a container's record changed, reached again along its path, each
 * step checked. */
static struct obj *undo_obj( struct model *m, struct parser *p, struct record *r )
{
	struct obj *root = path_root( m, &r->path, p );
	struct cursor c = path_walk( m, root, &r->path, r->path.nsteps, 1, 0, r->fp );
	if ( c.o == 0 )
		model_bug( m, "an undo whose path ends at nil" );
	return c.o;
}

static void undo_set( struct model *m, struct parser *p, struct record *r )
{
	struct obj *root = path_root( m, &r->path, p );
	struct cursor c = path_walk( m, root, &r->path, r->path.nsteps - 1, 1, 0, r->fp );
	struct place pl;
	struct value now;

	path_place( m, c, &r->path.steps[r->path.nsteps - 1], 1, &pl );
	now = pl.field != 0 ? *pl.field : v_tree( *pl.tslot );

	/* The place must still hold what the change wrote. */
	if ( !vfp_equal( vfp_of( now ), r->written ) )
		model_stop( m, "backing up found a value it didn't write" );

	/* The old value goes back with the record's reference, and the value the
	 * undone change put there is released (rules 3 and 4). */
	if ( pl.field != 0 )
		*pl.field = r->old;
	else
		*pl.tslot = r->old.tag == V_TREE ? r->old.u.t : 0;
	r->old = v_nil();
	value_release( m, now );
}

static void check_count( struct model *m, unsigned long now, unsigned long want )
{
	if ( now != want )
		model_stop( m, "backing up found a list or map changed since" );
}

static void undo_list( struct model *m, struct parser *p, struct record *r )
{
	struct list *l = (struct list*)undo_obj( m, p, r );
	struct el *el;

	check_count( m, l->changes, r->after );
	switch ( r->op ) {
	case OP_PUSH_TAIL:
	case OP_PUSH_HEAD:
		el = r->op == OP_PUSH_TAIL ? l->tail : l->head;
		list_unlink( l, el );
		el_free( m, el );
		break;
	case OP_POP_TAIL:
		list_link_tail( l, r->el );
		r->el = 0;
		break;
	case OP_POP_HEAD:
		list_link_head( l, r->el );
		r->el = 0;
		break;
	default:
		model_bug( m, "a list record of another op" );
	}
	l->changes = r->before;
}

static void undo_map( struct model *m, struct parser *p, struct record *r )
{
	struct map *map = (struct map*)undo_obj( m, p, r );
	struct el *el;
	struct value now;

	check_count( m, map->l.changes, r->after );
	switch ( r->op ) {
	case OP_INSERT:
		el = map_lookup( map, r->key );
		map_unlink( map, el );
		el_free( m, el );
		break;
	case OP_SET:
		el = map_lookup( map, r->key );
		now = el->val;
		el->val = r->old;
		r->old = v_nil();
		value_release( m, now );
		break;
	case OP_REMOVE:
		map_link( m, map, r->el, r->el_after );
		r->el = 0;
		break;
	default:
		model_bug( m, "a map record of another op" );
	}
	map->l.changes = r->before;
}

static void undo_stream_pull( struct model *m, struct parser *p, struct record *r )
{
	struct stream *s = (struct stream*)undo_obj( m, p, r );
	if ( s->pulls != r->after )
		model_stop( m, "backing up found the stream pulled from since" );
	tb_prepend( m, &s->rest, r->text, r->len );
	s->pulls = r->before;
}

static void check_front( struct model *m, struct input *in, unsigned long want )
{
	if ( in->front != want )
		model_stop( m, "backing up found the input changed since" );
}

static void check_steps( struct model *m, struct parser *q, unsigned long want )
{
	if ( (unsigned long)q->steps != want )
		model_stop( m, "backing up found a parser sent to since" );
}

static void undo_record( struct model *m, struct parser *p, struct record *r )
{
	struct input *in;
	struct parser *q;

	switch ( r->kind ) {
	case R_SET:
	case R_SET_WEAK:
		undo_set( m, p, r );
		break;
	case R_LIST:
		undo_list( m, p, r );
		break;
	case R_MAP:
		undo_map( m, p, r );
		break;
	case R_STREAM_PULL:
		undo_stream_pull( m, p, r );
		break;
	case R_CONSUME:
		/* What the step read goes back at the front of its own input. */
		check_front( m, p->input, r->after );
		tb_prepend( m, &p->input->text, r->text, 1 );
		p->input->front = r->before;
		break;
	case R_INPUT_PUSH:
		in = (struct input*)r->held;
		check_front( m, in, r->after );
		tb_take_front( m, &in->text, 0, r->len );
		in->front = r->before;
		break;
	case R_INPUT_PULL:
		in = (struct input*)r->held;
		check_front( m, in, r->after );
		tb_prepend( m, &in->text, r->text, r->len );
		in->front = r->before;
		break;
	case R_SEND:
		/* The target backs up to where it was before the send, and the text
		 * comes off the back of its input. */
		q = (struct parser*)r->held;
		check_steps( m, q, r->after );
		backup_to( m, q, r->before );
		tb_take_back( m, &q->input->text, r->len );
		break;
	case R_FINISH:
		q = (struct parser*)r->held;
		check_steps( m, q, r->after );
		backup_to( m, q, r->before );
		break;
	case R_PARSE:
		/* A parse in an action is undone only with the action (theory 1). */
		q = (struct parser*)r->held;
		check_steps( m, q, r->after );
		backup_to( m, q, 0 );
		break;
	case R_FINISHED:
		memcpy( p->points, r->points, r->npoints * sizeof(struct point) );
		p->npoints = r->npoints;
		p->finished = 0;
		break;
	case R_POINT:
		if ( r->op == OP_OPEN )
			p->npoints -= 1;
		else
			p->points[p->npoints++] = r->points[0];
		break;
	}

	/* The undo took over the record's references: what it holds is let go of
	 * last, as colm's _BKT releases its object last. */
	if ( holds_root( r ) )
		obj_downref( m, r->path.obj );
	obj_downref( m, r->held );
	r->held = 0;
}

/* Undoes a block's records, last first. */
void block_undo( struct model *m, struct parser *p, struct block *b )
{
	struct record *r = b->last;
	while ( r != 0 ) {
		struct record *prev = r->prev;
		undo_record( m, p, r );
		record_free( m, r );
		r = prev;
	}
	b->first = b->last = 0;
}

/* Releases the references of a block that never ran, as its parser is freed
 * (backing-up rule 5). */
void block_release( struct model *m, struct block *b )
{
	struct record *r = b->first;
	while ( r != 0 ) {
		struct record *next = r->next;
		value_release( m, r->old );
		if ( r->el != 0 )
			el_free( m, r->el );
		if ( holds_root( r ) )
			obj_downref( m, r->path.obj );
		obj_downref( m, r->held );
		record_free( m, r );
		r = next;
	}
	b->first = b->last = 0;
}
