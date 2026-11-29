/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * Structs, lists, maps and weak cells, as struct-lifetime-runtime.md and
 * weak-reference-design.md have them, and the paths every read and write of a
 * place goes through.
 */

#include <stdlib.h>
#include <string.h>

#include "model.h"

const struct mtype t_int = { K_INT, "int", 0, 0, 0, 0, 0 };
const struct mtype t_any = { K_TREE, "any", 0, 0, 0, 0, 0 };
const struct mtype t_parser = { K_PARSER, "parser", 0, 0, 0, 0, 0 };
const struct mtype t_input = { K_INPUT, "_input", 0, 0, 0, 0, 0 };
const struct mtype t_stream = { K_STREAM, "stream", 0, 0, 0, 0, 0 };

static void heap_link( struct model *m, struct obj *o )
{
	o->prev = 0;
	o->next = m->heap;
	if ( m->heap != 0 )
		m->heap->prev = o;
	m->heap = o;
}

static void heap_unlink( struct model *m, struct obj *o )
{
	if ( o->prev != 0 )
		o->prev->next = o->next;
	else
		m->heap = o->next;
	if ( o->next != 0 )
		o->next->prev = o->prev;
	o->prev = o->next = 0;
}

/* Every struct-like object starts with refs 1, the caller's. */
struct obj *obj_alloc( struct model *m, enum kind k,
		const struct mtype *type, size_t size )
{
	struct obj *o = model_alloc( m, k, size );
	o->type = type;
	o->refs = 1;
	heap_link( m, o );
	return o;
}

struct obj *obj_new( struct model *m, const struct mtype *type )
{
	struct sobj *s;
	int i;

	if ( type->kind != K_STRUCT )
		model_bug( m, "obj_new of a %s type", kind_name( type->kind ) );

	s = (struct sobj*)obj_alloc( m, K_STRUCT, type,
			sizeof(struct sobj) + type->nslots * sizeof(struct value) );
	for ( i = 0; i < type->nslots; i++ ) {
		const struct slot *slot = &type->slots[i];
		if ( slot->weak )
			s->fields[i].tag = V_WEAK;
		else if ( slot->type->kind == K_INT )
			s->fields[i] = v_int( 0 );
		else
			s->fields[i] = v_nil();
	}
	return &s->h;
}

struct obj *list_new( struct model *m, const struct mtype *type )
{
	if ( type->kind != K_LIST )
		model_bug( m, "list_new of a %s type", kind_name( type->kind ) );
	return obj_alloc( m, K_LIST, type, sizeof(struct list) );
}

struct obj *map_new( struct model *m, const struct mtype *type )
{
	struct map *map;

	if ( type->kind != K_MAP )
		model_bug( m, "map_new of a %s type", kind_name( type->kind ) );
	map = (struct map*)obj_alloc( m, K_MAP, type, sizeof(struct map) );
	map->tsize = 8;
	map->table = buf_new( m, map->tsize * sizeof(struct el*) );
	return &map->l.h;
}

void obj_upref( struct model *m, struct obj *o )
{
	if ( o != 0 ) {
		alloc_check( m, o );
		o->refs += 1;
	}
}

void value_upref( struct model *m, struct value v )
{
	if ( v.tag == V_TREE )
		tree_upref( m, v.u.t );
	else if ( v.tag == V_OBJ )
		obj_upref( m, v.u.o );
}

void value_release( struct model *m, struct value v )
{
	if ( v.tag == V_TREE )
		tree_downref( m, v.u.t );
	else if ( v.tag == V_OBJ )
		obj_downref( m, v.u.o );
	else if ( v.tag == V_WEAK )
		weak_free( m, v.u.w );
}

void el_free( struct model *m, struct el *el )
{
	value_release( m, el->val );
	model_release( m, el );
}

/* What freeing each kind releases (struct-lifetime-runtime.md, "What each kind
 * releases"). */
static void obj_teardown( struct model *m, struct obj *o )
{
	switch ( o->a.kind ) {
	case K_STRUCT: {
		struct sobj *s = (struct sobj*)o;
		int i;
		for ( i = 0; i < o->type->nslots; i++ ) {
			value_release( m, s->fields[i] );
			s->fields[i] = v_nil();
		}
		break;
	}
	case K_LIST:
	case K_MAP: {
		/* Its elements, from the head, in a loop. */
		struct list *l = (struct list*)o;
		struct el *el = l->head;
		while ( el != 0 ) {
			struct el *next = el->next;
			el_free( m, el );
			el = next;
		}
		l->head = l->tail = 0;
		if ( o->a.kind == K_MAP ) {
			buf_free( m, ( (struct map*)o )->table );
			( (struct map*)o )->table = 0;
		}
		break;
	}
	case K_PARSER:
		parser_teardown( m, (struct parser*)o );
		break;
	case K_INPUT:
		input_teardown( m, (struct input*)o );
		break;
	case K_STREAM:
		stream_teardown( m, (struct stream*)o );
		break;
	default:
		model_bug( m, "a teardown of a %s", kind_name( o->a.kind ) );
	}
}

void obj_free_now( struct model *m, struct obj *o )
{
	heap_unlink( m, o );
	obj_teardown( m, o );
	model_release( m, o );
}

/* The last strong reference frees the struct: its weak references are set to
 * nil, it leaves the heap list and goes on the list of structs to free, and
 * the outermost downref tears down what is on the list, one at a time, so
 * freeing never recurses in C from struct to struct (4). */
void obj_downref( struct model *m, struct obj *o )
{
	/* At exit model_free() frees every struct in turn, and may have freed o
	 * already. */
	if ( o == 0 || m->clearing_heap )
		return;

	alloc_check( m, o );
	if ( o->refs <= 0 )
		model_bug( m, "a downref of a struct with no references" );
	o->refs -= 1;
	if ( o->refs > 0 )
		return;

	weak_clear( m, o );
	heap_unlink( m, o );
	o->next = m->free_structs;
	m->free_structs = o;

	if ( !m->freeing_structs ) {
		m->freeing_structs = 1;
		while ( m->free_structs != 0 ) {
			struct obj *f = m->free_structs;
			m->free_structs = f->next;
			f->next = 0;
			obj_teardown( m, f );
			model_release( m, f );
		}
		m->freeing_structs = 0;
	}
}

/*
 * Weak cells (weak-reference-design.md, "The calls").
 */

static void weak_link( struct weak *w, struct obj *target )
{
	w->target = target;
	w->prev = 0;
	w->next = target->weak_head;
	if ( target->weak_head != 0 )
		target->weak_head->prev = w;
	target->weak_head = w;
}

static void weak_unlink( struct weak *w )
{
	if ( w->prev != 0 )
		w->prev->next = w->next;
	else
		w->target->weak_head = w->next;
	if ( w->next != 0 )
		w->next->prev = w->prev;
	w->target = 0;
	w->prev = w->next = 0;
}

struct weak *weak_new( struct model *m, struct obj *target )
{
	struct weak *w;
	if ( target == 0 )
		return 0;
	alloc_check( m, target );
	w = model_alloc( m, K_WEAK, sizeof(struct weak) );
	weak_link( w, target );
	return w;
}

/* Its target, or nil once the target is freed (11). It counts nothing. */
struct obj *weak_get( struct weak *w )
{
	return w != 0 ? w->target : 0;
}

/* Points a slot at a new target, for a write that is never undone: the cell
 * moves, with nothing allocated. */
void weak_set( struct model *m, struct weak **slot, struct obj *target )
{
	if ( target == 0 ) {
		weak_free( m, *slot );
		*slot = 0;
	}
	else if ( *slot == 0 ) {
		*slot = weak_new( m, target );
	}
	else {
		alloc_check( m, *slot );
		alloc_check( m, target );
		if ( (*slot)->target != 0 )
			weak_unlink( *slot );
		weak_link( *slot, target );
	}
}

/* At exit a target may be freed before a cell that points at it, so while
 * clearing_heap is set a cell is freed without leaving a list. */
void weak_free( struct model *m, struct weak *w )
{
	if ( w == 0 )
		return;
	alloc_check( m, w );
	if ( !m->clearing_heap && w->target != 0 )
		weak_unlink( w );
	model_release( m, w );
}

/* Step 1 of freeing a struct: every cell that points at it reads nil. */
void weak_clear( struct model *m, struct obj *target )
{
	struct weak *w = target->weak_head;
	(void)m;
	while ( w != 0 ) {
		struct weak *next = w->next;
		w->target = 0;
		w->prev = w->next = 0;
		w = next;
	}
	target->weak_head = 0;
}

/*
 * Places. A weak place holds a cell; what goes in and comes out is a strong
 * reference, or nil (12).
 */

static void place_store( struct model *m, struct value *place, int weak, struct value v )
{
	if ( weak ) {
		if ( v.tag != V_NIL && v.tag != V_OBJ )
			model_bug( m, "a weak place given what isn't a struct" );
		place->tag = V_WEAK;
		place->u.w = weak_new( m, v.tag == V_OBJ ? v.u.o : 0 );
	}
	else {
		value_upref( m, v );
		*place = v;
	}
}

static struct value place_read( struct model *m, const struct value *place )
{
	struct value v = *place;
	if ( v.tag == V_WEAK )
		v = v_obj( weak_get( v.u.w ) );
	value_upref( m, v );
	return v;
}

static int value_weak( const struct mtype *type )
{
	return type->value != 0 && type->value->weak;
}

static struct el *el_new( struct model *m )
{
	return model_alloc( m, K_ELEMENT, sizeof(struct el) );
}

/*
 * Lists.
 */

void list_link_tail( struct list *l, struct el *el )
{
	el->next = 0;
	el->prev = l->tail;
	if ( l->tail != 0 )
		l->tail->next = el;
	else
		l->head = el;
	l->tail = el;
	l->length += 1;
}

void list_link_head( struct list *l, struct el *el )
{
	el->prev = 0;
	el->next = l->head;
	if ( l->head != 0 )
		l->head->prev = el;
	else
		l->tail = el;
	l->head = el;
	l->length += 1;
}

void list_unlink( struct list *l, struct el *el )
{
	if ( el->prev != 0 )
		el->prev->next = el->next;
	else
		l->head = el->next;
	if ( el->next != 0 )
		el->next->prev = el->prev;
	else
		l->tail = el->prev;
	el->prev = el->next = 0;
	l->length -= 1;
}

/*
 * Maps. The elements are on the map's list in insertion order, and in its
 * table by key.
 */

static size_t map_bucket( const struct map *map, long key )
{
	uint64_t h = (uint64_t)key * 0x9e3779b97f4a7c15ull;
	return (size_t)( h >> 32 ) & ( map->tsize - 1 );
}

struct el *map_lookup( const struct map *map, long key )
{
	struct el *el = map->table[map_bucket( map, key )];
	while ( el != 0 && el->key != key )
		el = el->hnext;
	return el;
}

static void map_rehash( struct model *m, struct map *map )
{
	struct el *el;
	buf_free( m, map->table );
	map->tsize *= 2;
	map->table = buf_new( m, map->tsize * sizeof(struct el*) );
	for ( el = map->l.head; el != 0; el = el->next ) {
		size_t b = map_bucket( map, el->key );
		el->hnext = map->table[b];
		map->table[b] = el;
	}
}

/* Puts el in the map after the element after, or at the head. */
void map_link( struct model *m, struct map *map, struct el *el, struct el *after )
{
	size_t b;

	if ( after == 0 )
		list_link_head( &map->l, el );
	else {
		el->prev = after;
		el->next = after->next;
		if ( after->next != 0 )
			after->next->prev = el;
		else
			map->l.tail = el;
		after->next = el;
		map->l.length += 1;
	}

	if ( (size_t)map->l.length > map->tsize )
		map_rehash( m, map );
	else {
		b = map_bucket( map, el->key );
		el->hnext = map->table[b];
		map->table[b] = el;
	}
}

void map_unlink( struct map *map, struct el *el )
{
	struct el **p = &map->table[map_bucket( map, el->key )];
	while ( *p != el )
		p = &(*p)->hnext;
	*p = el->hnext;
	el->hnext = 0;
	list_unlink( &map->l, el );
}

/*
 * Paths.
 */

static struct path path_root_only( enum root root, struct obj *o )
{
	struct path p;
	memset( &p, 0, sizeof(p) );
	p.root = root;
	p.obj = o;
	return p;
}

struct path path_ctx( void )
{
	return path_root_only( R_CONTEXT, 0 );
}

struct path path_global( void )
{
	return path_root_only( R_GLOBAL, 0 );
}

struct path path_obj( struct obj *o )
{
	return path_root_only( R_OBJ, o );
}

static struct path path_step( struct path p, enum step_kind k, int i )
{
	if ( p.nsteps == PATH_STEPS )
		model_bug( 0, "a path longer than %d steps", PATH_STEPS );
	p.steps[p.nsteps].k = k;
	p.steps[p.nsteps].i = i;
	p.nsteps += 1;
	return p;
}

struct path path_field( struct path p, int i )
{
	return path_step( p, S_FIELD, i );
}

struct path path_kid( struct path p, int i )
{
	return path_step( p, S_KID, i );
}

struct path path_attr( struct path p, int i )
{
	return path_step( p, S_ATTR, i );
}


/* The root a path starts at. A path from the context starts at ctx_of's: the
 * running parser's, or, as a record is undone, its own parser's. */
struct obj *path_root( struct model *m, const struct path *p, struct parser *ctx_of )
{
	switch ( p->root ) {
	case R_CONTEXT:
		if ( ctx_of == 0 )
			model_bug( m, "a path from the context outside an action" );
		return ctx_of->ctx;
	case R_GLOBAL:
		return m->global;
	case R_OBJ:
		if ( p->obj != 0 )
			alloc_check( m, p->obj );
		return p->obj;
	}
	model_bug( m, "a path with no root" );
}

static struct value *field_of( struct model *m, struct obj *o, const struct step *s,
		const struct slot **slot )
{
	if ( o->a.kind != K_STRUCT )
		model_bug( m, "a path steps through a %s", kind_name( o->a.kind ) );
	if ( s->k != S_FIELD )
		model_bug( m, "a path takes a kid or attribute of a struct" );
	if ( s->i < 0 || s->i >= o->type->nslots )
		model_bug( m, "a path names field %d of %s", s->i, o->type->name );
	if ( slot != 0 )
		*slot = &o->type->slots[s->i];
	return &( (struct sobj*)o )->fields[s->i];
}

static struct tree **tree_slot_of( struct model *m, struct tree *t,
		const struct step *s, int write )
{
	if ( s->k == S_KID ) {
		if ( s->i < 0 || s->i >= t->nkids ) {
			model_stop( m, "%s a kid a tree doesn't have",
					write ? "setting" : "reading" );
		}
		return &t->kids[s->i];
	}
	if ( s->k == S_ATTR ) {
		if ( s->i < 0 || s->i >= t->nattrs ) {
			model_stop( m, "%s an attribute a tree doesn't have",
					write ? "setting" : "reading" );
		}
		return &t->attrs[s->i];
	}
	model_bug( m, "a path takes a field of a tree" );
}

/* Nil where a step was to go on from: colm's own stops. */
static void nil_stop( struct model *m, const struct step *next, int write )
		__attribute__ ((noreturn));

static void nil_stop( struct model *m, const struct step *next, int write )
{
	if ( next->k == S_FIELD )
		model_stop( m, "%s a field of a nil struct", write ? "setting" : "reading" );
	model_stop( m, "%s a kid or attribute of a nil tree", write ? "setting" : "reading" );
}

/* As an undo walks the path again, each step must reach what the change's did
 * (theory 6). */
static void check_step( struct model *m, unsigned long found, unsigned long want )
{
	if ( found == 0 )
		model_stop( m, "backing up found nil on its write's path" );
	if ( found != want )
		model_stop( m, "backing up found another object on its write's path" );
}

/* Takes the first n steps of p from root. For a write, it splits each shared
 * tree on the way, from the struct field down, as colm's get_field_split()
 * does. fp, if given, gets the serial of what each step reaches, after the
 * split. check, if given, is what an undo compares each step with, before the
 * split. A walk that takes every step can end at nil, which the caller
 * reports. */
struct cursor path_walk( struct model *m, struct obj *root, const struct path *p,
		int n, int write, unsigned long *fp, const unsigned long *check )
{
	struct cursor c = { root, 0 };
	int i;

	if ( root == 0 ) {
		if ( p->nsteps == 0 )
			return c;
		nil_stop( m, &p->steps[0], write );
	}

	for ( i = 0; i < n; i++ ) {
		const struct step *s = &p->steps[i];
		const struct step *next = i + 1 < p->nsteps ? &p->steps[i + 1] : 0;

		if ( c.o != 0 ) {
			struct value *v = field_of( m, c.o, s, 0 );
			struct obj *o = 0;

			if ( v->tag == V_OBJ )
				o = v->u.o;
			else if ( v->tag == V_WEAK )
				o = weak_get( v->u.w );
			else if ( v->tag == V_INT )
				model_bug( m, "a path steps through an int" );

			if ( check != 0 ) {
				check_step( m, v->tag == V_TREE ? serial_of( v->u.t ) :
						serial_of( o ), check[i] );
			}

			if ( v->tag == V_TREE ) {
				if ( write )
					tree_split( m, &v->u.t );
				c.o = 0;
				c.t = v->u.t;
			}
			else {
				c.o = o;
			}
		}
		else {
			struct tree **slot = tree_slot_of( m, c.t, s, write );
			if ( check != 0 )
				check_step( m, serial_of( *slot ), check[i] );
			if ( *slot != 0 && write )
				tree_split( m, slot );
			c.t = *slot;
		}

		if ( c.o == 0 && c.t == 0 ) {
			if ( next == 0 )
				return c;
			nil_stop( m, next, write );
		}

		/* A struct in a pointer tree is read out, not stepped into. */
		if ( c.t != 0 && ( c.t->flags & ( PT_STRONG | PT_WEAK ) ) && next != 0 )
			model_bug( m, "a path steps through a pointer tree" );

		if ( fp != 0 )
			fp[i] = serial_of( c.o != 0 ? (void*)c.o : (void*)c.t );
	}
	return c;
}

void path_place( struct model *m, struct cursor c, const struct step *s,
		int write, struct place *pl )
{
	memset( pl, 0, sizeof(*pl) );
	if ( c.o != 0 ) {
		const struct slot *slot;
		pl->field = field_of( m, c.o, s, &slot );
		pl->weak = slot->weak;
		pl->is_int = slot->type->kind == K_INT;
	}
	else {
		pl->tslot = tree_slot_of( m, c.t, s, write );
	}
}

/* Walks to the object p ends at, a list, a map or a stream, for a call that
 * works on it. A call that changes it is a change for #714's rule. */
struct obj *walk_obj( struct model *m, const struct path *p, enum kind k,
		const char *nil_msg, unsigned long *fp, int change )
{
	struct obj *root;
	struct cursor c;

	if ( change )
		global_change_rule( m, p );
	root = path_root( m, p, m->running );
	c = path_walk( m, root, p, p->nsteps, 1, fp, 0 );

	if ( c.t != 0 )
		model_bug( m, "a path to a %s ends at a tree", kind_name( k ) );
	if ( c.o == 0 )
		model_stop( m, "%s", nil_msg );
	if ( c.o->a.kind != k )
		model_bug( m, "a path to a %s ends at a %s", kind_name( k ),
				kind_name( c.o->a.kind ) );
	return c.o;
}

/* Walks to the object p ends at, to read it. */
static struct obj *read_obj( struct model *m, const struct path *p, enum kind k,
		const char *nil_msg )
{
	struct obj *root = path_root( m, p, m->running );
	struct cursor c = path_walk( m, root, p, p->nsteps, 0, 0, 0 );
	if ( c.o == 0 || c.o->a.kind != k )
		model_stop( m, "%s", nil_msg );
	return c.o;
}

struct vfp vfp_of( struct value v )
{
	struct vfp f = { v.tag, 0, 0 };
	if ( v.tag == V_INT )
		f.i = v.u.i;
	else if ( v.tag != V_NIL )
		f.serial = serial_of( v.u.t );
	return f;
}

/* #714's rule (theory 5): what a new parser runs doesn't change a global, or
 * take a reference out of one. The model checks it as the call is made; colm
 * checks it at compile time. */
void global_change_rule( struct model *m, const struct path *p )
{
	if ( p->root == R_GLOBAL && m->fence && under_new_parser( m ) )
		model_refuse( m, "a new parser's action changes a global" );
}

static void global_take_rule( struct model *m, const struct path *p, struct value v )
{
	if ( p->root == R_GLOBAL && m->fence && under_new_parser( m ) &&
			( v.tag == V_OBJ || ( v.tag == V_TREE && tree_holds_ptr( v.u.t ) ) ) )
		model_refuse( m, "a new parser's action takes a reference out of a global" );
}

struct value path_get( struct model *m, const struct path *p )
{
	struct obj *root = path_root( m, p, m->running );
	struct value v;
	struct place pl;
	struct cursor c;

	if ( p->nsteps == 0 ) {
		v = v_obj( root );
		global_take_rule( m, p, v );
		obj_upref( m, root );
		return v;
	}

	c = path_walk( m, root, p, p->nsteps - 1, 0, 0, 0 );
	path_place( m, c, &p->steps[p->nsteps - 1], 0, &pl );

	if ( pl.field != 0 )
		v = place_read( m, pl.field );
	else {
		tree_upref( m, *pl.tslot );
		v = v_tree( *pl.tslot );
	}
	global_take_rule( m, p, v );
	return v;
}

static void check_place_value( struct model *m, const struct place *pl, struct value v )
{
	if ( pl->field != 0 ) {
		if ( pl->is_int != ( v.tag == V_INT ) )
			model_bug( m, "an int place and a value of another kind" );
		if ( pl->weak && v.tag != V_NIL && v.tag != V_OBJ )
			model_bug( m, "a weak place given what isn't a struct" );
	}
	else if ( v.tag != V_TREE && v.tag != V_NIL )
		model_bug( m, "a tree's kid or attribute given what isn't a tree" );
}

/* A write in a parser's action records how to undo it in the parser's current
 * block (colm's _WV); outside code's records nothing (_WC). */
void path_set( struct model *m, const struct path *p, struct value v )
{
	struct obj *root = path_root( m, p, m->running );
	unsigned long fp[PATH_STEPS];
	struct record *r = 0;
	struct place pl;
	struct cursor c;

	if ( p->nsteps == 0 )
		model_bug( m, "a place named by no step" );
	global_change_rule( m, p );

	c = path_walk( m, root, p, p->nsteps - 1, 1, fp, 0 );
	path_place( m, c, &p->steps[p->nsteps - 1], 1, &pl );
	check_place_value( m, &pl, v );

	if ( m->running != 0 ) {
		r = record_new( m, pl.field != 0 && pl.weak ? R_SET_WEAK : R_SET );
		record_path( m, r, p, fp, p->nsteps - 1 );
	}

	if ( pl.field != 0 && pl.weak ) {
		struct obj *target = v.tag == V_OBJ ? v.u.o : 0;
		if ( r != 0 ) {
			/* A weak write that can be undone never moves a cell: it makes
			 * one for the new target, and the record keeps the old one,
			 * which counts nothing (weak-reference-design.md). */
			r->old = *pl.field;
			pl.field->u.w = weak_new( m, target );
			r->written = vfp_of( *pl.field );
		}
		else {
			weak_set( m, &pl.field->u.w, target );
		}
	}
	else if ( pl.field != 0 ) {
		struct value old = *pl.field;
		value_upref( m, v );
		*pl.field = v;

		/* The old value's reference moves into the record (backing-up
		 * rule 1). */
		if ( r != 0 ) {
			r->old = old;
			r->written = vfp_of( v );
		}
		else {
			value_release( m, old );
		}
	}
	else {
		struct tree *old = *pl.tslot;
		struct tree *t = v.tag == V_TREE ? v.u.t : 0;
		tree_upref( m, t );
		*pl.tslot = t;
		if ( r != 0 ) {
			r->old = v_tree( old );
			r->written = vfp_of( v_tree( t ) );
		}
		else {
			tree_downref( m, old );
		}
	}
}

/*
 * List and map calls, through a path that ends at the list or map. Each change
 * adds one to its changes, which its record keeps.
 */

static struct record *container_record( struct model *m, enum rkind kind, enum rop op,
		const struct path *p, const unsigned long *fp, unsigned long before,
		unsigned long after )
{
	struct record *r = record_new( m, kind );
	r->op = op;
	record_path( m, r, p, fp, p->nsteps );
	r->before = before;
	r->after = after;
	return r;
}

static void list_push( struct model *m, const struct path *p, struct value v, int tail )
{
	unsigned long fp[PATH_STEPS];
	struct list *l = (struct list*)walk_obj( m, p, K_LIST, "push onto a nil list", fp, 1 );
	struct el *el = el_new( m );

	place_store( m, &el->val, value_weak( l->h.type ), v );
	if ( tail )
		list_link_tail( l, el );
	else
		list_link_head( l, el );
	l->changes += 1;

	if ( m->running != 0 ) {
		container_record( m, R_LIST, tail ? OP_PUSH_TAIL : OP_PUSH_HEAD, p, fp,
				l->changes - 1, l->changes );
	}
}

void list_push_tail( struct model *m, const struct path *p, struct value v )
{
	list_push( m, p, v, 1 );
}

void list_push_head( struct model *m, const struct path *p, struct value v )
{
	list_push( m, p, v, 0 );
}

/* A pop in an action gives its element to the record, which puts it back or
 * frees it with the parser. */
static struct value list_pop( struct model *m, const struct path *p, int tail )
{
	unsigned long fp[PATH_STEPS];
	struct list *l = (struct list*)walk_obj( m, p, K_LIST, "pop from a nil list", fp, 1 );
	struct el *el;
	struct value v;

	if ( l->length == 0 )
		model_stop( m, "pop from an empty list" );

	el = tail ? l->tail : l->head;
	list_unlink( l, el );
	l->changes += 1;

	v = place_read( m, &el->val );
	if ( m->running != 0 ) {
		struct record *r = container_record( m, R_LIST, tail ? OP_POP_TAIL : OP_POP_HEAD,
				p, fp, l->changes - 1, l->changes );
		r->el = el;
	}
	else {
		el_free( m, el );
	}
	return v;
}

struct value list_pop_tail( struct model *m, const struct path *p )
{
	return list_pop( m, p, 1 );
}

struct value list_pop_head( struct model *m, const struct path *p )
{
	return list_pop( m, p, 0 );
}

long list_length( struct model *m, const struct path *p )
{
	return ( (struct list*)read_obj( m, p, K_LIST, "length of a nil list" ) )->length;
}

static void map_add( struct model *m, const struct path *p, const unsigned long *fp,
		struct map *map, long key, struct value v )
{
	struct el *el = el_new( m );
	el->key = key;
	place_store( m, &el->val, value_weak( map->l.h.type ), v );
	map_link( m, map, el, map->l.tail );
	map->l.changes += 1;

	if ( m->running != 0 ) {
		struct record *r = container_record( m, R_MAP, OP_INSERT, p, fp,
				map->l.changes - 1, map->l.changes );
		r->key = key;
	}
}

int map_insert( struct model *m, const struct path *p, long key, struct value v )
{
	unsigned long fp[PATH_STEPS];
	struct map *map = (struct map*)walk_obj( m, p, K_MAP, "insert into a nil map", fp, 1 );

	/* An insert of a key the map has changes nothing, as colm's does. */
	if ( map_lookup( map, key ) != 0 )
		return 0;
	map_add( m, p, fp, map, key, v );
	return 1;
}

void map_set( struct model *m, const struct path *p, long key, struct value v )
{
	unsigned long fp[PATH_STEPS];
	struct map *map = (struct map*)walk_obj( m, p, K_MAP, "set in a nil map", fp, 1 );
	struct el *el = map_lookup( map, key );
	struct value old;

	if ( el == 0 ) {
		map_add( m, p, fp, map, key, v );
		return;
	}

	old = el->val;
	place_store( m, &el->val, value_weak( map->l.h.type ), v );
	map->l.changes += 1;

	/* The old value moves into the record. */
	if ( m->running != 0 ) {
		struct record *r = container_record( m, R_MAP, OP_SET, p, fp,
				map->l.changes - 1, map->l.changes );
		r->key = key;
		r->old = old;
	}
	else {
		value_release( m, old );
	}
}

struct value map_remove( struct model *m, const struct path *p, long key )
{
	unsigned long fp[PATH_STEPS];
	struct map *map = (struct map*)walk_obj( m, p, K_MAP, "remove from a nil map", fp, 1 );
	struct el *el = map_lookup( map, key ), *after;
	struct value v;

	if ( el == 0 )
		return v_nil();

	after = el->prev;
	map_unlink( map, el );
	map->l.changes += 1;
	v = place_read( m, &el->val );

	if ( m->running != 0 ) {
		struct record *r = container_record( m, R_MAP, OP_REMOVE, p, fp,
				map->l.changes - 1, map->l.changes );
		r->key = key;
		r->el = el;
		r->el_after = after;
	}
	else {
		el_free( m, el );
	}
	return v;
}

struct value map_find( struct model *m, const struct path *p, long key )
{
	struct map *map = (struct map*)read_obj( m, p, K_MAP, "find in a nil map" );
	struct el *el = map_lookup( map, key );
	struct value v = el != 0 ? place_read( m, &el->val ) : v_nil();
	global_take_rule( m, p, v );
	return v;
}
