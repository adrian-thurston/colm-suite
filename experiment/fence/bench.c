/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * fence-bench: what the copy at hand-off costs, in time and memory, against
 * the size of the graph a context reaches, from one entry to 100,000. Each
 * graph is built in a context, then copied with fence_copy(). It prints a
 * Markdown table.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/utsname.h>

#include "model.h"

#ifndef BENCH_FLAGS
#define BENCH_FLAGS "?"
#endif

#define RUNS 5

/* s2 { K: int, T: tree }, s3 { K: int, T: tree, P: weak<s3> }, and their
 * maps and lists. */
static const struct mtype t_tree = { K_TREE, "tree", 0, 0, 0, 0, 0 };
static const struct mtype t_leaf = { K_TREE, "leaf", 0, 0, 0, 0, 0 };
static const struct slot s2_slots[] = { { "K", &t_int, 0 }, { "T", &t_tree, 0 } };
static const struct mtype t_s2 = { K_STRUCT, "s2", 2, s2_slots, 0, 0, 0 };
static const struct mtype t_s3;
static const struct slot s3_slots[] = {
	{ "K", &t_int, 0 }, { "T", &t_tree, 0 }, { "P", &t_s3, 1 }
};
static const struct mtype t_s3 = { K_STRUCT, "s3", 3, s3_slots, 0, 0, 0 };
static const struct slot s2_value = { "value", &t_s2, 0 };
static const struct slot s3_value = { "value", &t_s3, 0 };
static const struct mtype t_map_s2 = { K_MAP, "map<int,s2>", 0, 0, &s2_value, 0, 0 };
static const struct mtype t_list_s2 = { K_LIST, "list<s2>", 0, 0, &s2_value, 0, 0 };
static const struct mtype t_map_s3 = { K_MAP, "map<int,s3>", 0, 0, &s3_value, 0, 0 };

/* A leaf that holds a struct, at the bottom of the tree_ref graph. */
static const struct slot leaf_s_slots[] = { { "a0", &t_s2, 0 } };
static const struct mtype t_leaf_s = { K_TREE, "leaf_s", 1, leaf_s_slots, 0, 0, 0 };

/* bctx { M: map<int,s2>, L1: list<s2>, L2: list<s2>, W: map<int,s3>, T: tree } */
static const struct slot bctx_slots[] = {
	{ "M", &t_map_s2, 0 }, { "L1", &t_list_s2, 0 }, { "L2", &t_list_s2, 0 },
	{ "W", &t_map_s3, 0 }, { "T", &t_tree, 0 }
};
static const struct mtype t_bctx = { K_STRUCT, "bctx", 5, bctx_slots, 0, 0, 0 };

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

/* A tree of three nodes, none holding a reference. */
static struct tree *small_tree( struct model *m )
{
	return tree_node( m, &t_tree, 2, tree_leaf( m, &t_leaf, "a" ),
			tree_leaf( m, &t_leaf, "b" ) );
}

/* An entry: a struct with its key and its own small tree. */
static struct obj *entry( struct model *m, const struct mtype *type, long k )
{
	struct obj *e = obj_new( m, type );
	struct path key = f1( e, 0 );
	set_tree( m, f1( e, 1 ), small_tree( m ) );
	path_set( m, &key, v_int( k ) );
	return e;
}

enum graph { G_MAP, G_MAP_LISTS, G_MAP_WEAK, G_TREE, G_TREE_REF, G_COUNT };

static const char *graph_names[G_COUNT] = {
	"map", "map_lists", "map_weak", "tree", "tree_ref"
};

static struct obj *build( struct model *m, enum graph g, long n )
{
	struct obj *c = obj_new( m, &t_bctx );
	struct path mp = f1( c, 0 ), l1 = f1( c, 1 ), l2 = f1( c, 2 ), wp = f1( c, 3 );
	struct obj *prev = 0;
	struct tree *t;
	long i;

	switch ( g ) {
	case G_MAP:
	case G_MAP_LISTS:
		set_obj( m, mp, map_new( m, &t_map_s2 ) );
		if ( g == G_MAP_LISTS ) {
			set_obj( m, l1, list_new( m, &t_list_s2 ) );
			set_obj( m, l2, list_new( m, &t_list_s2 ) );
		}
		for ( i = 0; i < n; i++ ) {
			struct obj *e = entry( m, &t_s2, i );
			map_insert( m, &mp, i, v_obj( e ) );
			if ( g == G_MAP_LISTS ) {
				list_push_tail( m, &l1, v_obj( e ) );
				list_push_tail( m, &l2, v_obj( e ) );
			}
			obj_downref( m, e );
		}
		break;
	case G_MAP_WEAK:
		/* Each entry has a weak reference to the one before it. */
		set_obj( m, wp, map_new( m, &t_map_s3 ) );
		for ( i = 0; i < n; i++ ) {
			struct obj *e = entry( m, &t_s3, i );
			struct path pp = f1( e, 2 );
			path_set( m, &pp, v_obj( prev ) );
			map_insert( m, &wp, i, v_obj( e ) );
			prev = e;
			obj_downref( m, e );
		}
		break;
	case G_TREE:
	case G_TREE_REF:
		/* A chain of n nodes, each the one kid of the node above, as a
		 * right-recursive list's parse tree is. tree_ref's bottom leaf holds a
		 * struct, so the copy takes the whole chain. */
		if ( g == G_TREE_REF ) {
			struct obj *e = entry( m, &t_s2, 0 );
			struct tree *p = tree_ptr( m, e );
			t = tree_leaf( m, &t_leaf_s, "z" );
			tree_set_attr( m, t, 0, p );
			tree_downref( m, p );
			obj_downref( m, e );
		}
		else {
			t = tree_leaf( m, &t_leaf, "z" );
		}
		for ( i = 1; i < n; i++ )
			t = tree_node( m, &t_tree, 1, t );
		set_tree( m, f1( c, 4 ), t );
		break;
	default:
		break;
	}
	return c;
}

static double now_us( void )
{
	struct timespec ts;
	clock_gettime( CLOCK_MONOTONIC, &ts );
	return ts.tv_sec * 1e6 + ts.tv_nsec / 1e3;
}

static int cmp_double( const void *a, const void *b )
{
	double x = *(const double*)a, y = *(const double*)b;
	return x < y ? -1 : x > y;
}

static double median( double *v )
{
	qsort( v, RUNS, sizeof(double), cmp_double );
	return v[RUNS / 2];
}

static size_t live_bytes( struct model *m )
{
	size_t total = 0;
	int k;
	for ( k = 0; k < K_COUNT; k++ )
		total += m->live_bytes[k];
	return total;
}

static void row( enum graph g, long n )
{
	double build_us[RUNS], copy_us[RUNS];
	struct copy_stats stats;
	struct model *m;
	struct obj *c, *copy;
	size_t before, bytes = 0;
	int r;

	for ( r = 0; r < RUNS; r++ ) {
		double t0;
		m = model_new( 0, 1 );
		t0 = now_us();
		c = build( m, g, n );
		build_us[r] = now_us() - t0;
		obj_downref( m, c );
		model_free( m );
	}

	m = model_new( 0, 1 );
	c = build( m, g, n );
	for ( r = 0; r < RUNS; r++ ) {
		double t0;
		before = live_bytes( m );
		t0 = now_us();
		copy = fence_copy( m, c );
		copy_us[r] = now_us() - t0;
		bytes = live_bytes( m ) - before;
		stats = m->copy_stats;
		obj_downref( m, copy );
	}
	obj_downref( m, c );
	model_free( m );

	{
		double b = median( build_us ), cp = median( copy_us );
		printf( "| %s | %ld | %.1f | %.1f | %.2f | %zu | %ld | %ld | %ld | %ld | %ld |\n",
				graph_names[g], n, b, cp, b > 0 ? cp / b : 0.0, bytes,
				stats.structs, stats.trees_copied, stats.trees_shared,
				stats.weak_fixed, stats.memo );
	}
	fflush( stdout );
}

static void machine( void )
{
	struct utsname u;
	char line[256];
	FILE *cpu = fopen( "/proc/cpuinfo", "r" );

	uname( &u );
	printf( "- machine: %s\n", u.machine );
	if ( cpu != 0 ) {
		while ( fgets( line, sizeof(line), cpu ) != 0 ) {
			if ( strncmp( line, "model name", 10 ) == 0 ) {
				char *colon = strchr( line, ':' );
				printf( "- cpu:%s", colon != 0 ? colon + 1 : line );
				break;
			}
		}
		fclose( cpu );
	}
	printf( "- compiler: gcc %s\n", __VERSION__ );
	printf( "- flags: %s\n", BENCH_FLAGS );
	printf( "- each allocation's header (the model's own checks): %zu bytes\n",
			sizeof(struct alloc) );
	printf( "- times: the median of %d runs, in microseconds\n\n", RUNS );
}

int main( void )
{
	static const long sizes[] = { 1, 10, 100, 1000, 10000, 100000 };
	int g, i;

	machine();
	printf( "| graph | N | build | copy | copy / build | bytes copied | structs | "
			"trees copied | trees shared | weak fixed | memo |\n" );
	printf( "|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|\n" );
	for ( g = 0; g < G_COUNT; g++ ) {
		for ( i = 0; i < (int)( sizeof(sizes) / sizeof(sizes[0]) ); i++ )
			row( g, sizes[i] );
	}
	return 0;
}
