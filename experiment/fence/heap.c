/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * The model's heap and its own checks: every allocation's header, the state
 * check, the live counts, the stop, and the leak report at exit. None of this
 * is colm's design.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "model.h"

#define LIVE_MAGIC  0x4c495645u
#define FREED_MAGIC 0x46524545u

static const char *kind_names[K_COUNT] = {
	"int", "struct", "list", "map", "parser", "input", "stream", "tree",
	"element", "weak", "record", "block", "buffer"
};

/* How model_free() reports what is lost: "lost structs: N", as colm's
 * COLM_LEAK_CHECK does. The weak-reference design calls its cells "lost
 * weak". */
static const char *kind_lost[K_COUNT] = {
	"ints", "structs", "structs", "structs", "structs", "structs", "structs",
	"trees", "elements", "weak", "records", "blocks", "buffers"
};

const char *kind_name( enum kind k )
{
	return kind_names[k];
}

static void link_alloc( struct alloc **head, struct alloc *a )
{
	a->aprev = 0;
	a->anext = *head;
	if ( *head != 0 )
		(*head)->aprev = a;
	*head = a;
}

static void unlink_alloc( struct alloc **head, struct alloc *a )
{
	if ( a->aprev != 0 )
		a->aprev->anext = a->anext;
	else
		*head = a->anext;
	if ( a->anext != 0 )
		a->anext->aprev = a->aprev;
	a->aprev = a->anext = 0;
}

void *model_alloc( struct model *m, enum kind k, size_t size )
{
	struct alloc *a = calloc( 1, size );
	if ( a == 0 ) {
		fflush( stdout );
		fprintf( stderr, "bug: out of memory\n" );
		exit( 6 );
	}

	a->state = LIVE_MAGIC;
	a->kind = k;
	a->serial = ++m->serial;
	a->size = size;
	link_alloc( &m->live[k], a );
	m->nlive[k] += 1;
	m->nalloc[k] += 1;
	m->live_bytes[k] += size;
	return a;
}

/* By default a freed block keeps its freed state, and its kind's freed list
 * keeps it until model_free(), so a later use or a second free is seen by the
 * state check and memory is never reused under a stale pointer. Built with
 * MODEL_MALLOC, it goes back to malloc, so valgrind sees a use after free. */
void model_release( struct model *m, void *p )
{
	struct alloc *a = p;
	alloc_check( m, a );

	unlink_alloc( &m->live[a->kind], a );
	m->nlive[a->kind] -= 1;
	m->live_bytes[a->kind] -= a->size;
	a->state = FREED_MAGIC;

#ifdef MODEL_MALLOC
	free( a );
#else
	link_alloc( &m->freed[a->kind], a );
#endif
}

void alloc_check( struct model *m, const void *p )
{
	const struct alloc *a = p;
	if ( a->state != LIVE_MAGIC ) {
		if ( a->state == FREED_MAGIC )
			model_bug( m, "a freed %s was used", kind_names[a->kind] );
		model_bug( m, "a pointer to no allocation was used" );
	}
}

/* Owned memory, kept as an allocation of its own so that a stop frees it. */
struct buf
{
	struct alloc a;
	char data[] __attribute__ ((aligned (16)));
};

void *buf_new( struct model *m, size_t size )
{
	struct buf *b = model_alloc( m, K_BUF, sizeof(struct buf) + size );
	return b->data;
}

static struct buf *buf_of( void *data )
{
	return (struct buf*)( (char*)data - offsetof( struct buf, data ) );
}

void *buf_resize( struct model *m, void *data, size_t size )
{
	void *n = buf_new( m, size );
	if ( data != 0 ) {
		struct buf *old = buf_of( data );
		size_t had = old->a.size - sizeof(struct buf);
		memcpy( n, data, had < size ? had : size );
		model_release( m, old );
	}
	return n;
}

void buf_free( struct model *m, void *data )
{
	if ( data != 0 )
		model_release( m, buf_of( data ) );
}

/* Frees every allocation there is, live and freed, without following any
 * reference or count, then the model. */
static void free_all( struct model *m )
{
	int k;
	for ( k = 0; k < K_COUNT; k++ ) {
		struct alloc *lists[2] = { m->live[k], m->freed[k] };
		int l;
		for ( l = 0; l < 2; l++ ) {
			struct alloc *a = lists[l];
			while ( a != 0 ) {
				struct alloc *next = a->anext;
				free( a );
				a = next;
			}
		}
		m->live[k] = m->freed[k] = 0;
	}
	free( m->log );
	free( m );
}

static void end_run( struct model *m, const char *what, int status,
		const char *fmt, va_list args ) __attribute__ ((noreturn));

static void end_run( struct model *m, const char *what, int status,
		const char *fmt, va_list args )
{
	fflush( stdout );
	fprintf( stderr, "%s: ", what );
	vfprintf( stderr, fmt, args );
	fprintf( stderr, "\n" );
	free_all( m );
	exit( status );
}

/* Stands for colm's runtime_error(): the program stops cleanly. */
void model_stop( struct model *m, const char *fmt, ... )
{
	va_list args;
	va_start( args, fmt );
	end_run( m, "fatal", 1, fmt, args );
}

/* Stands for a colm compile error: the program can't be written. */
void model_refuse( struct model *m, const char *fmt, ... )
{
	va_list args;
	va_start( args, fmt );
	end_run( m, "refused", 2, fmt, args );
}

/* The model's own error. It frees nothing: the state may be anything. */
void model_bug( struct model *m, const char *fmt, ... )
{
	va_list args;
	(void)m;
	fflush( stdout );
	fprintf( stderr, "bug: " );
	va_start( args, fmt );
	vfprintf( stderr, fmt, args );
	va_end( args );
	fprintf( stderr, "\n" );
	exit( 6 );
}

void model_log( struct model *m, const char *fmt, ... )
{
	va_list args;
	char line[256];
	int len;

	va_start( args, fmt );
	len = vsnprintf( line, sizeof(line), fmt, args );
	va_end( args );
	if ( len < 0 || (size_t)len >= sizeof(line) )
		model_bug( m, "a log line too long" );

	/* Room for a "; ", the line and its 0. */
	if ( m->log_len + 2 + len + 1 > m->log_cap ) {
		m->log_cap = ( m->log_len + 2 + len + 1 ) * 2;
		m->log = realloc( m->log, m->log_cap );
	}

	/* Lines are separated by a "; ". */
	if ( m->log_len > 0 ) {
		memcpy( m->log + m->log_len, "; ", 2 );
		m->log_len += 2;
	}
	memcpy( m->log + m->log_len, line, len + 1 );
	m->log_len += len;
}

struct model *model_new( const struct mtype *global_type, int fence )
{
	static const struct mtype t_global = { K_STRUCT, "global", 0, 0, 0, 0, 0 };

	struct model *m = calloc( 1, sizeof(struct model) );
	m->fence = fence;
	m->log = calloc( 1, 1 );
	m->log_cap = 1;
	m->global = obj_new( m, global_type != 0 ? global_type : &t_global );
	return m;
}

/* The model's exit, as struct-lifetime-runtime.md's: the program's own
 * reference goes, then what is left on the heap list is lost, and is freed
 * with clearing_heap set. Then whatever else is still live is lost. */
void model_free( struct model *m )
{
	int lost = 0;
	long structs = 0;
	struct obj *o;
	int k;

	obj_downref( m, m->global );
	m->global = 0;

	for ( o = m->heap; o != 0; o = o->next )
		structs += 1;
	if ( structs > 0 ) {
		fprintf( stderr, "lost %s: %ld\n", kind_lost[K_STRUCT], structs );
		lost = 1;
	}

	m->clearing_heap = 1;
	while ( m->heap != 0 ) {
		o = m->heap;
		obj_free_now( m, o );
	}

	for ( k = K_TREE; k < K_COUNT; k++ ) {
		if ( m->nlive[k] > 0 ) {
			fprintf( stderr, "lost %s: %ld\n", kind_lost[k], m->nlive[k] );
			lost = 1;
		}
	}

	if ( lost ) {
		free_all( m );
		exit( 3 );
	}

	free_all( m );
}

/*
 * The pointer table: open addressing on the pointer.
 */

static size_t ptab_slot( const struct ptab *t, uintptr_t key )
{
	uint64_t h = ( (uint64_t)key >> 4 ) * 0x9e3779b97f4a7c15ull;
	return (size_t)( h >> 32 ) & ( t->size - 1 );
}

void ptab_init( struct model *m, struct ptab *t )
{
	t->size = 64;
	t->len = 0;
	t->keys = buf_new( m, t->size * sizeof(uintptr_t) );
	t->vals = buf_new( m, t->size * sizeof(uintptr_t) );
}

void ptab_free( struct model *m, struct ptab *t )
{
	buf_free( m, t->keys );
	buf_free( m, t->vals );
	t->keys = t->vals = 0;
	t->size = t->len = 0;
}

int ptab_get( const struct ptab *t, const void *key, uintptr_t *val )
{
	uintptr_t k = (uintptr_t)key;
	size_t i = ptab_slot( t, k );
	while ( t->keys[i] != 0 ) {
		if ( t->keys[i] == k ) {
			if ( val != 0 )
				*val = t->vals[i];
			return 1;
		}
		i = ( i + 1 ) & ( t->size - 1 );
	}
	return 0;
}

static void ptab_grow( struct model *m, struct ptab *t )
{
	uintptr_t *keys = t->keys, *vals = t->vals;
	size_t size = t->size, i;

	t->size = size * 2;
	t->len = 0;
	t->keys = buf_new( m, t->size * sizeof(uintptr_t) );
	t->vals = buf_new( m, t->size * sizeof(uintptr_t) );
	for ( i = 0; i < size; i++ ) {
		if ( keys[i] != 0 )
			ptab_put( m, t, (void*)keys[i], vals[i] );
	}
	buf_free( m, keys );
	buf_free( m, vals );
}

void ptab_put( struct model *m, struct ptab *t, const void *key, uintptr_t val )
{
	uintptr_t k = (uintptr_t)key;
	size_t i;

	if ( ( t->len + 1 ) * 2 > t->size )
		ptab_grow( m, t );

	i = ptab_slot( t, k );
	while ( t->keys[i] != 0 && t->keys[i] != k )
		i = ( i + 1 ) & ( t->size - 1 );
	if ( t->keys[i] == 0 )
		t->len += 1;
	t->keys[i] = k;
	t->vals[i] = val;
}
