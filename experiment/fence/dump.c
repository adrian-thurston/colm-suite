/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * The canonical text of a graph, for the tests' checks. Objects and trees are
 * numbered in the order they are first reached, so sharing shows as a back
 * reference, "@3", and a weak reference shows its target's number, "nil", or
 * "out" for a target the graph doesn't reach strongly. Serials and addresses
 * never appear, so a copy dumps as its original. It recurses, and is for the
 * tests' small graphs.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "model.h"

struct dumper
{
	struct model *m;
	struct ptab num;
	struct ptab printed;
	long next;
	int pass;
	char *out;
	size_t len, cap;
};

static void put( struct dumper *d, const char *fmt, ... )
		__attribute__ ((format (printf, 2, 3)));

static void put( struct dumper *d, const char *fmt, ... )
{
	va_list args;
	int len;

	if ( d->pass == 1 )
		return;

	va_start( args, fmt );
	len = vsnprintf( 0, 0, fmt, args );
	va_end( args );

	if ( d->len + len + 1 > d->cap ) {
		d->cap = ( d->len + len + 1 ) * 2;
		d->out = realloc( d->out, d->cap );
	}
	va_start( args, fmt );
	vsnprintf( d->out + d->len, len + 1, fmt, args );
	va_end( args );
	d->len += len;
}

/* Whether to go into p: in the first pass, the first time it is reached; in
 * the second, the first time it is printed, as "@n" after that. */
static int visit( struct dumper *d, const void *p, const char *name )
{
	uintptr_t n;
	if ( d->pass == 1 ) {
		if ( ptab_get( &d->num, p, 0 ) )
			return 0;
		ptab_put( d->m, &d->num, p, ++d->next );
		return 1;
	}

	ptab_get( &d->num, p, &n );
	if ( ptab_get( &d->printed, p, 0 ) ) {
		put( d, "@%ld", (long)n );
		return 0;
	}
	ptab_put( d->m, &d->printed, p, 1 );
	put( d, "%s#%ld", name, (long)n );
	return 1;
}

static void dump_obj( struct dumper *d, struct obj *o );
static void dump_tree( struct dumper *d, struct tree *t );

static void dump_weak( struct dumper *d, const char *prefix, struct weak *w )
{
	struct obj *target = weak_get( w );
	uintptr_t n;

	if ( target == 0 )
		put( d, "%snil", prefix );
	else if ( d->pass == 2 && ptab_get( &d->num, target, &n ) )
		put( d, "%s@%ld", prefix, (long)n );
	else
		put( d, "%sout", prefix );
}

static void dump_value( struct dumper *d, struct value v )
{
	switch ( v.tag ) {
	case V_NIL:
		put( d, "nil" );
		break;
	case V_INT:
		put( d, "%ld", v.u.i );
		break;
	case V_TREE:
		dump_tree( d, v.u.t );
		break;
	case V_OBJ:
		dump_obj( d, v.u.o );
		break;
	case V_WEAK:
		dump_weak( d, "weak->", v.u.w );
		break;
	}
}

static void dump_obj( struct dumper *d, struct obj *o )
{
	int i;
	struct el *el;

	if ( !visit( d, o, o->type->name ) )
		return;

	switch ( o->a.kind ) {
	case K_STRUCT:
		put( d, "{" );
		for ( i = 0; i < o->type->nslots; i++ ) {
			put( d, "%s%s: ", i > 0 ? ", " : "", o->type->slots[i].name );
			dump_value( d, ( (struct sobj*)o )->fields[i] );
		}
		put( d, "}" );
		break;
	case K_LIST:
		put( d, "[" );
		for ( el = ( (struct list*)o )->head; el != 0; el = el->next ) {
			put( d, "%s", el->prev != 0 ? ", " : "" );
			dump_value( d, el->val );
		}
		put( d, "]" );
		break;
	case K_MAP:
		put( d, "{" );
		for ( el = ( (struct list*)o )->head; el != 0; el = el->next ) {
			put( d, "%s%ld: ", el->prev != 0 ? ", " : "", el->key );
			dump_value( d, el->val );
		}
		put( d, "}" );
		break;
	case K_STREAM:
		put( d, "{rest \"%s\", out \"%s\"}", stream_rest( o ), stream_output( o ) );
		break;
	default:
		break;
	}
}

static void dump_tree( struct dumper *d, struct tree *t )
{
	int i;

	if ( t->flags & PT_STRONG ) {
		if ( visit( d, t, "ptr" ) ) {
			put( d, "->" );
			dump_obj( d, t->ptr.o );
		}
		return;
	}
	if ( t->flags & PT_WEAK ) {
		if ( visit( d, t, "wptr" ) )
			dump_weak( d, "->", t->ptr.w );
		return;
	}

	if ( !visit( d, t, t->type->name ) )
		return;

	if ( t->text != 0 )
		put( d, "\"%s\"", t->text );
	if ( t->nkids > 0 ) {
		put( d, "(" );
		for ( i = 0; i < t->nkids; i++ ) {
			put( d, "%s", i > 0 ? ", " : "" );
			if ( t->kids[i] != 0 )
				dump_tree( d, t->kids[i] );
			else
				put( d, "nil" );
		}
		put( d, ")" );
	}
	if ( t->nattrs > 0 ) {
		put( d, "[" );
		for ( i = 0; i < t->nattrs; i++ ) {
			const char *name = i < t->type->nslots ? t->type->slots[i].name : "?";
			put( d, "%s%s: ", i > 0 ? ", " : "", name );
			if ( t->attrs[i] != 0 )
				dump_tree( d, t->attrs[i] );
			else
				put( d, "nil" );
		}
		put( d, "]" );
	}
}

char *value_dump( struct model *m, struct value v )
{
	struct dumper d;
	memset( &d, 0, sizeof(d) );
	d.m = m;
	d.out = calloc( 1, 1 );
	d.cap = 1;
	ptab_init( m, &d.num );
	ptab_init( m, &d.printed );

	d.pass = 1;
	dump_value( &d, v );
	d.pass = 2;
	dump_value( &d, v );

	ptab_free( m, &d.num );
	ptab_free( m, &d.printed );
	return d.out;
}

char *obj_dump( struct model *m, struct obj *o )
{
	return value_dump( m, v_obj( o ) );
}
