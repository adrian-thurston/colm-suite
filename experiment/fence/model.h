/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * A standalone model of colm's trees, reference-counted structs and weak
 * references, for #788. It follows #663's designs in doc/colm/design/, and
 * isn't linked into libcolm. A number in brackets, as (4), is a requirement
 * of struct-lifetime-requirements.md.
 */

#ifndef _FENCE_MODEL_H
#define _FENCE_MODEL_H

#include <stddef.h>
#include <stdint.h>

struct model;
struct obj;
struct tree;
struct weak;

/* What an allocation is, and what a declared type is. K_INT is a type's kind
 * only. K_BUF is memory an allocation owns, such as a map's table, so that a
 * stop can free it through the kinds' lists. */
enum kind
{
	K_INT, K_STRUCT, K_LIST, K_MAP, K_PARSER, K_INPUT, K_STREAM, K_TREE,
	K_ELEMENT, K_WEAK, K_RECORD, K_BLOCK, K_BUF, K_COUNT
};

/*
 * The heap (heap.c). These are the model's own checks, not colm's design.
 */

/* Every allocation starts with this: its state word, its kind, a serial
 * unique for the run, its size, and its links on its kind's list. */
struct alloc
{
	unsigned state;
	enum kind kind;
	unsigned long serial;
	size_t size;
	struct alloc *aprev, *anext;
};

/*
 * Declared types, what colm's compiler knows.
 */

struct slot
{
	const char *name;
	const struct mtype *type;
	int weak;
};

struct mtype
{
	enum kind kind;
	const char *name;
	int nslots;                       /* a struct's fields; a tree's attributes */
	const struct slot *slots;
	const struct slot *value;         /* a list's or a map's value */
	int nkid_types;                   /* the types a tree's children are declared to have */
	const struct mtype *const *kid_types;
};

extern const struct mtype t_int, t_any, t_parser, t_input, t_stream, t_ptr;

/*
 * Values. A place holds a struct value whose tag matches its slot. V_WEAK is
 * found only in a weak place: what the calls take and give is never weak.
 */

enum vtag { V_NIL, V_INT, V_TREE, V_OBJ, V_WEAK };

struct value
{
	enum vtag tag;
	union {
		long i;
		struct tree *t;
		struct obj *o;
		struct weak *w;
	} u;
};

static inline struct value v_nil( void )
{
	struct value v = { V_NIL, { 0 } };
	return v;
}

static inline struct value v_int( long i )
{
	struct value v = { V_INT, { .i = i } };
	return v;
}

static inline struct value v_tree( struct tree *t )
{
	struct value v = { t != 0 ? V_TREE : V_NIL, { .t = t } };
	return v;
}

static inline struct value v_obj( struct obj *o )
{
	struct value v = { o != 0 ? V_OBJ : V_NIL, { .o = o } };
	return v;
}

/*
 * Structs, lists, maps and weak cells (struct.c), as
 * struct-lifetime-runtime.md and weak-reference-design.md have them.
 */

/* The header of every struct-like object: a struct, a list, a map, a parser,
 * an input or a stream. prev and next link it on the heap list while it lives,
 * and next on the list of structs to free while it is being freed. */
struct obj
{
	struct alloc a;
	const struct mtype *type;
	long refs;
	struct weak *weak_head;
	struct obj *prev, *next;
};

/* A user struct or a context, and the global. */
struct sobj
{
	struct obj h;
	struct value fields[];
};

/* A list's or a map's element. It isn't counted, isn't on the heap list, and
 * belongs to its list or map alone. */
struct el
{
	struct alloc a;
	struct el *prev, *next;
	struct el *hnext;
	long key;
	struct value val;
};

struct list
{
	struct obj h;
	struct el *head, *tail;
	long length;
	unsigned long changes;
};

/* A map's elements are on its list in insertion order, and in its table by
 * key. */
struct map
{
	struct list l;
	struct el **table;
	size_t tsize;
};

struct weak
{
	struct alloc a;
	struct obj *target;
	struct weak *prev, *next;
};

/*
 * Trees (tree.c).
 */

/* A pointer tree: an attribute that holds a struct, strongly or through a
 * cell, as colm's LEL_ID_PTR with AF_STRUCT_PTR or AF_WEAK_PTR. */
#define PT_STRONG 0x1
#define PT_WEAK   0x2

struct tree
{
	struct alloc a;
	const struct mtype *type;
	long refs;
	unsigned flags;
	int nkids, nattrs;
	struct tree **kids, **attrs;
	union {
		struct obj *o;
		struct weak *w;
	} ptr;
	char *text;
};

/*
 * Paths. Every read and write of a place goes through one.
 */

enum root { R_CONTEXT, R_GLOBAL, R_OBJ };
enum step_kind { S_FIELD, S_KID, S_ATTR };

#define PATH_STEPS 8

struct step
{
	enum step_kind k;
	int i;
};

struct path
{
	enum root root;
	struct obj *obj;
	int nsteps;
	struct step steps[PATH_STEPS];
};

/*
 * The model.
 */

struct model
{
	int fence;
	struct obj *global;

	/* The heap list, and the list of structs to free. */
	struct obj *heap;
	struct obj *free_structs;
	int freeing_structs;
	int clearing_heap;

	unsigned long serial;
	struct alloc *live[K_COUNT];
	struct alloc *freed[K_COUNT];
	long nlive[K_COUNT];
	unsigned long nalloc[K_COUNT];
	size_t live_bytes[K_COUNT];

	char *log;
	size_t log_len, log_cap;
};

/* heap.c */
struct model *model_new( const struct mtype *global_type, int fence );
void model_free( struct model *m );
void model_stop( struct model *m, const char *fmt, ... )
		__attribute__ ((noreturn, format (printf, 2, 3)));
void model_refuse( struct model *m, const char *fmt, ... )
		__attribute__ ((noreturn, format (printf, 2, 3)));
void model_bug( struct model *m, const char *fmt, ... )
		__attribute__ ((noreturn, format (printf, 2, 3)));
void model_log( struct model *m, const char *fmt, ... )
		__attribute__ ((format (printf, 2, 3)));

void *model_alloc( struct model *m, enum kind k, size_t size );
void model_release( struct model *m, void *p );
void alloc_check( struct model *m, const void *p );
const char *kind_name( enum kind k );

static inline unsigned long serial_of( const void *p )
{
	return p != 0 ? ( (const struct alloc*)p )->serial : 0;
}

void *buf_new( struct model *m, size_t size );
void *buf_resize( struct model *m, void *data, size_t size );
void buf_free( struct model *m, void *data );

/* A table from pointer to word, for the dump and the copy's memo. */
struct ptab
{
	uintptr_t *keys, *vals;
	size_t size, len;
};

void ptab_init( struct model *m, struct ptab *t );
void ptab_free( struct model *m, struct ptab *t );
int ptab_get( const struct ptab *t, const void *key, uintptr_t *val );
void ptab_put( struct model *m, struct ptab *t, const void *key, uintptr_t val );

/* struct.c */
struct obj *obj_new( struct model *m, const struct mtype *type );
struct obj *list_new( struct model *m, const struct mtype *type );
struct obj *map_new( struct model *m, const struct mtype *type );
void obj_upref( struct model *m, struct obj *o );
void obj_downref( struct model *m, struct obj *o );
void obj_free_now( struct model *m, struct obj *o );

void value_upref( struct model *m, struct value v );
void value_release( struct model *m, struct value v );

struct weak *weak_new( struct model *m, struct obj *target );
struct obj *weak_get( struct weak *w );
void weak_set( struct model *m, struct weak **slot, struct obj *target );
void weak_free( struct model *m, struct weak *w );
void weak_clear( struct model *m, struct obj *target );

struct path path_ctx( void );
struct path path_global( void );
struct path path_obj( struct obj *o );
struct path path_field( struct path p, int i );
struct path path_kid( struct path p, int i );
struct path path_attr( struct path p, int i );

struct value path_get( struct model *m, const struct path *p );
void path_set( struct model *m, const struct path *p, struct value v );

void list_push_tail( struct model *m, const struct path *p, struct value v );
void list_push_head( struct model *m, const struct path *p, struct value v );
struct value list_pop_tail( struct model *m, const struct path *p );
struct value list_pop_head( struct model *m, const struct path *p );
long list_length( struct model *m, const struct path *p );

int map_insert( struct model *m, const struct path *p, long key, struct value v );
void map_set( struct model *m, const struct path *p, long key, struct value v );
struct value map_remove( struct model *m, const struct path *p, long key );
struct value map_find( struct model *m, const struct path *p, long key );

/* tree.c */
struct tree *tree_leaf( struct model *m, const struct mtype *type, const char *text );
struct tree *tree_node( struct model *m, const struct mtype *type, int nkids, ... );
struct tree *tree_ptr( struct model *m, struct obj *o );
struct tree *tree_weak_ptr( struct model *m, struct obj *o );
void tree_upref( struct model *m, struct tree *t );
void tree_downref( struct model *m, struct tree *t );
struct tree *tree_split( struct model *m, struct tree **slot );
void tree_set_kid( struct model *m, struct tree *t, int i, struct tree *kid );
void tree_set_attr( struct model *m, struct tree *t, int i, struct tree *attr );
struct tree *tree_kid( struct tree *t, int i );
struct tree *tree_attr( struct tree *t, int i );
struct obj *tree_ptr_get( struct tree *t );

/* dump.c */
char *value_dump( struct model *m, struct value v );
char *obj_dump( struct model *m, struct obj *o );

#endif
