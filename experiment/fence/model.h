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
struct parser;
struct record;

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
 * Inputs, streams and the model parser (parser.c).
 */

/* Text that grows at both ends. data[start + len] is always 0. */
struct tbuf
{
	char *data;
	size_t start, len, cap;
};

/* A parser's input. front counts the changes at its front: a step's read, a
 * push, a pull, and the undo of each. A send's append at the back doesn't
 * count. */
struct input
{
	struct obj h;
	struct tbuf text;
	unsigned long front;
	struct parser *owner;
};

/* What a stream has to read, its count of pulls, and what was written to it,
 * which is never undone. */
struct stream
{
	struct obj h;
	struct tbuf rest;
	unsigned long pulls;
	struct tbuf out;
};

/* Each character is a token. A '(' opens a point the parser can back up to,
 * a ')' closes it, and a '!' backs up to it and takes the same text again
 * with the alternative actions, or, on the alternative path, closes it. Any
 * other character runs its action, if it has one. */
typedef void (*action_fn)( struct model *m, struct parser *p, char tok );

struct grammar
{
	const char *name;
	action_fn primary[128];
	action_fn alt[128];
};

struct point
{
	long steps;
	int alt;
};

#define MAX_POINTS 16

/* The records of one step, in order. */
struct block
{
	struct alloc a;
	long step;
	struct block *prev, *next;
	struct record *first, *last;
};

struct parser
{
	struct obj h;
	const struct grammar *g;
	struct obj *ctx;
	struct input *input;
	int restartable;
	int finished;
	long steps;
	struct block *first, *last;
	struct point points[MAX_POINTS];
	int npoints;

	/* What m->running was when the send or the parse that runs it began. */
	struct parser *caller;
};

/* An item of a parse: its text, or a function, which stands for the item's
 * code, that returns it (malloc'd). */
struct item
{
	const char *text;
	char *(*fn)( struct model *m, void *arg );
	void *arg;
};

/*
 * The undo log (undo.c). Records follow struct-lifetime-backing-up.md for what
 * they hold, and keep theory item 6's fingerprint.
 */

enum rkind
{
	R_SET, R_SET_WEAK, R_LIST, R_MAP, R_STREAM_PULL, R_CONSUME,
	R_INPUT_PUSH, R_INPUT_PULL, R_SEND, R_FINISH, R_PARSE, R_FINISHED,
	R_POINT
};

enum rop
{
	OP_PUSH_TAIL, OP_PUSH_HEAD, OP_POP_TAIL, OP_POP_HEAD,
	OP_INSERT, OP_SET, OP_REMOVE, OP_OPEN, OP_CLOSE
};

/* What a value was, by serial, never by pointer. */
struct vfp
{
	enum vtag tag;
	long i;
	unsigned long serial;
};

struct record
{
	struct alloc a;
	enum rkind kind;
	enum rop op;
	struct record *prev, *next;

	/* A change through a path: the path, its R_OBJ root held, and the serial
	 * of what each step reached. */
	struct path path;
	unsigned long fp[PATH_STEPS];

	struct value old;           /* what goes back, held (a cell, for R_SET_WEAK) */
	struct vfp written;         /* what the change put there */
	struct el *el;              /* a popped or removed element, the record's alone */
	struct el *el_after;        /* a removed map element's neighbour */
	long key;

	unsigned long before, after;   /* a count: changes, pulls, front or steps */
	struct obj *held;           /* an input or a parser, held */
	char *text;                 /* a buffer */
	size_t len;
	struct point *points;       /* a buffer, for R_FINISHED and R_POINT */
	int npoints;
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

	/* The parser whose action is running, or nil for outside code. */
	struct parser *running;

	/* What the last fence_copy() did, for the bench. */
	struct copy_stats {
		long structs;
		long trees_copied;
		long trees_shared;
		long weak_fixed;
		long memo;
	} copy_stats;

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

/* For undo.c and parser.c. */
struct cursor
{
	struct obj *o;
	struct tree *t;
};

struct place
{
	struct value *field;
	int weak;
	int is_int;
	struct tree **tslot;
};

struct obj *obj_alloc( struct model *m, enum kind k, const struct mtype *type, size_t size );
struct obj *path_root( struct model *m, const struct path *p, struct parser *ctx_of );
struct cursor path_walk( struct model *m, struct obj *root, const struct path *p, int n,
		int write, unsigned long *fp, const unsigned long *check );
void path_place( struct model *m, struct cursor c, const struct step *s, int write,
		struct place *pl );
struct obj *walk_obj( struct model *m, const struct path *p, enum kind k,
		const char *nil_msg, unsigned long *fp, int change );
struct vfp vfp_of( struct value v );
void el_free( struct model *m, struct el *el );
void list_link_tail( struct list *l, struct el *el );
void list_link_head( struct list *l, struct el *el );
void list_unlink( struct list *l, struct el *el );
struct el *map_lookup( const struct map *map, long key );
void map_link( struct model *m, struct map *map, struct el *el, struct el *after );
void map_unlink( struct map *map, struct el *el );

/* parser.c */
struct obj *stream_new( struct model *m, const char *text );
char *stream_pull( struct model *m, const struct path *p, long n );
void stream_write( struct model *m, const struct path *p, const char *text );
const char *stream_rest( struct obj *s );
const char *stream_output( struct obj *s );

void input_push( struct model *m, struct obj *in, const char *text );
char *input_pull( struct model *m, struct obj *in, long n );

struct parser *new_parser( struct model *m, const struct grammar *g, struct obj *ctx );
void parser_send( struct model *m, struct parser *p, const char *text );
void parser_finish( struct model *m, struct parser *p );
struct obj *parser_context( struct model *m, struct parser *p );
struct obj *parser_gets( struct model *m, struct parser *p );
void model_parse( struct model *m, const struct grammar *g, struct obj *ctx,
		const struct item *items, int n );

void parser_teardown( struct model *m, struct parser *p );
void input_teardown( struct model *m, struct input *in );
void stream_teardown( struct model *m, struct stream *s );
void backup_to( struct model *m, struct parser *p, long n );
void tb_prepend( struct model *m, struct tbuf *b, const char *text, size_t n );
void tb_take_front( struct model *m, struct tbuf *b, char *dest, size_t n );
void tb_take_back( struct model *m, struct tbuf *b, size_t n );

/* undo.c */
struct record *record_new( struct model *m, enum rkind kind );
struct record *record_in( struct model *m, struct block *b, enum rkind kind );
void record_path( struct model *m, struct record *r, const struct path *p,
		const unsigned long *fp, int nfp );
void block_undo( struct model *m, struct parser *p, struct block *b );
void block_release( struct model *m, struct block *b );

/* fence.c */
int type_can_hold( const struct mtype *type, enum kind k );
struct obj *fence_copy( struct model *m, struct obj *ctx );

/* The fence's rules (struct.c, parser.c). */
int under_new_parser( struct model *m );
void global_change_rule( struct model *m, const struct path *p );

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
int tree_holds_ptr( struct tree *t );
struct tree *tree_blank( struct model *m, struct tree *like );

/* dump.c */
char *value_dump( struct model *m, struct value v );
char *obj_dump( struct model *m, struct obj *o );

#endif
