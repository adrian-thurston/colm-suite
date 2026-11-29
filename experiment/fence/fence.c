/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * The fence: a new parser gets a deep copy of the graph its context reaches
 * (theory 2). The walk follows the real pointers, by run-time type, so a cast
 * or an any hides nothing from it. A memo from original to copy copies each
 * object once, which keeps sharing and cycles. Weak references are fixed up
 * after, to the copy of their target, or nil.
 */

#include <stdlib.h>
#include <string.h>

#include "model.h"

#define MAX_SEEN 256

static int reaches( const struct mtype *t, enum kind k, const struct mtype **seen, int *nseen )
{
	int i;

	if ( t == 0 )
		return 0;
	if ( t->kind == k )
		return 1;
	for ( i = 0; i < *nseen; i++ ) {
		if ( seen[i] == t )
			return 0;
	}
	if ( *nseen == MAX_SEEN )
		model_bug( 0, "more than %d types", MAX_SEEN );
	seen[(*nseen)++] = t;

	for ( i = 0; i < t->nslots; i++ ) {
		if ( !t->slots[i].weak && reaches( t->slots[i].type, k, seen, nseen ) )
			return 1;
	}
	if ( t->value != 0 && !t->value->weak && reaches( t->value->type, k, seen, nseen ) )
		return 1;
	for ( i = 0; i < t->nkid_types; i++ ) {
		if ( reaches( t->kid_types[i], k, seen, nseen ) )
			return 1;
	}
	return 0;
}

/* Whether a value of the declared type can hold one of kind k through strong
 * references, as colm's compiler would see it. It follows declared types
 * only: an any declares nothing it holds. */
int type_can_hold( const struct mtype *type, enum kind k )
{
	const struct mtype *seen[MAX_SEEN];
	int nseen = 0;
	return reaches( type, k, seen, &nseen );
}

struct fixup
{
	struct weak **cellp;
	struct obj *target;
};

struct frame
{
	struct tree *t;
	int next;
};

struct copy
{
	struct ptab memo;
	struct obj **work;          /* pairs of original and copy */
	size_t nwork, capwork;
	struct fixup *fix;
	size_t nfix, capfix;
	struct frame *stack;
	size_t nstack, capstack;
};

/* The arrays are buffers, so that a stop part way frees them. */
static void *grow( struct model *m, void *data, size_t *cap, size_t elsize )
{
	*cap = *cap == 0 ? 64 : *cap * 2;
	return buf_resize( m, data, *cap * elsize );
}

static void add_fixup( struct model *m, struct copy *cp, struct weak **cellp,
		struct obj *target )
{
	if ( cp->nfix == cp->capfix )
		cp->fix = grow( m, cp->fix, &cp->capfix, sizeof(struct fixup) );
	cp->fix[cp->nfix].cellp = cellp;
	cp->fix[cp->nfix].target = target;
	cp->nfix += 1;
}

/* The copy of a struct, a list or a map reached strongly, counted. A stream
 * is shared, and is in the memo as itself. A parser or an input can't be
 * copied: the declared types missed it, as an any or a cast does. */
static struct obj *copy_obj( struct model *m, struct copy *cp, struct obj *o )
{
	uintptr_t got;
	struct obj *c;

	alloc_check( m, o );
	switch ( o->a.kind ) {
	case K_STREAM:
		if ( !ptab_get( &cp->memo, o, 0 ) )
			ptab_put( m, &cp->memo, o, (uintptr_t)o );
		obj_upref( m, o );
		return o;
	case K_PARSER:
		model_stop( m, "the context given to a new parser reaches a parser" );
	case K_INPUT:
		model_stop( m, "the context given to a new parser reaches an input" );
	default:
		break;
	}

	if ( ptab_get( &cp->memo, o, &got ) ) {
		obj_upref( m, (struct obj*)got );
		return (struct obj*)got;
	}

	if ( o->a.kind == K_STRUCT )
		c = obj_new( m, o->type );
	else if ( o->a.kind == K_LIST )
		c = list_new( m, o->type );
	else if ( o->a.kind == K_MAP )
		c = map_new( m, o->type );
	else
		model_bug( m, "a copy of a %s", kind_name( o->a.kind ) );

	ptab_put( m, &cp->memo, o, (uintptr_t)c );
	m->copy_stats.structs += 1;

	/* Its fields or its elements are filled when it comes off the work list,
	 * so that the copy never recurses in C. */
	if ( cp->nwork + 2 > cp->capwork )
		cp->work = grow( m, cp->work, &cp->capwork, sizeof(struct obj*) );
	cp->work[cp->nwork++] = o;
	cp->work[cp->nwork++] = c;
	return c;
}

/* The copy of a pointer tree, with refs 0. A strong one to a stream is shared
 * as it is. */
static struct tree *copy_ptr( struct model *m, struct copy *cp, struct tree *t )
{
	struct tree *n;
	struct obj *target;

	if ( t->flags & PT_STRONG ) {
		if ( t->ptr.o->a.kind == K_STREAM ) {
			if ( !ptab_get( &cp->memo, t->ptr.o, 0 ) )
				ptab_put( m, &cp->memo, t->ptr.o, (uintptr_t)t->ptr.o );
			return t;
		}
		n = tree_blank( m, t );
		n->ptr.o = copy_obj( m, cp, t->ptr.o );
		return n;
	}

	/* A weak one gets a cell of its own at the fix-up. */
	n = tree_blank( m, t );
	target = weak_get( t->ptr.w );
	if ( target != 0 )
		add_fixup( m, cp, &n->ptr.w, target );
	return n;
}

static struct tree *memo_tree( struct copy *cp, struct tree *t )
{
	uintptr_t got = 0;
	ptab_get( &cp->memo, t, &got );
	return (struct tree*)got;
}

/* The copy of a tree, counted, post-order with a stack of its own. A node is
 * copied if a pointer tree, other than a strong one to a stream, is among its
 * attributes, or an attribute or a kid of it is copied. Any other node is
 * shared, as a copy-on-write value. The walk visits every node it reaches. */
static struct tree *copy_tree( struct model *m, struct copy *cp, struct tree *t )
{
	struct tree *result;

	if ( t == 0 )
		return 0;
	if ( ( result = memo_tree( cp, t ) ) != 0 ) {
		tree_upref( m, result );
		return result;
	}

	cp->nstack = 0;
	if ( cp->capstack == 0 )
		cp->stack = grow( m, cp->stack, &cp->capstack, sizeof(struct frame) );
	cp->stack[cp->nstack].t = t;
	cp->stack[cp->nstack].next = 0;
	cp->nstack += 1;

	while ( cp->nstack > 0 ) {
		struct frame *f = &cp->stack[cp->nstack - 1];
		struct tree *n = f->t;
		int i, needed = 0;

		alloc_check( m, n );
		if ( n->flags & ( PT_STRONG | PT_WEAK ) ) {
			result = copy_ptr( m, cp, n );
			if ( result == n )
				m->copy_stats.trees_shared += 1;
			else
				m->copy_stats.trees_copied += 1;
			ptab_put( m, &cp->memo, n, (uintptr_t)result );
			cp->nstack -= 1;
			continue;
		}

		/* Its kids and attributes first. */
		if ( f->next < n->nkids + n->nattrs ) {
			struct tree *c = n->kids[f->next++];
			if ( c != 0 && memo_tree( cp, c ) == 0 ) {
				if ( cp->nstack == cp->capstack ) {
					cp->stack = grow( m, cp->stack, &cp->capstack,
							sizeof(struct frame) );
				}
				cp->stack[cp->nstack].t = c;
				cp->stack[cp->nstack].next = 0;
				cp->nstack += 1;
			}
			continue;
		}

		for ( i = 0; i < n->nkids + n->nattrs; i++ ) {
			struct tree *c = n->kids[i];
			if ( c != 0 && memo_tree( cp, c ) != c )
				needed = 1;
		}

		if ( needed ) {
			result = tree_blank( m, n );
			for ( i = 0; i < n->nkids + n->nattrs; i++ ) {
				struct tree *c = n->kids[i];
				if ( c != 0 ) {
					result->kids[i] = memo_tree( cp, c );
					tree_upref( m, result->kids[i] );
				}
			}
			m->copy_stats.trees_copied += 1;
		}
		else {
			result = n;
			m->copy_stats.trees_shared += 1;
		}
		ptab_put( m, &cp->memo, n, (uintptr_t)result );
		cp->nstack -= 1;
	}

	result = memo_tree( cp, t );
	tree_upref( m, result );
	return result;
}

/* Copies a place's value into the copy's place. */
static void copy_value( struct model *m, struct copy *cp, const struct value *src,
		struct value *dst )
{
	struct obj *target;

	switch ( src->tag ) {
	case V_NIL:
	case V_INT:
		*dst = *src;
		break;
	case V_OBJ:
		*dst = v_obj( copy_obj( m, cp, src->u.o ) );
		break;
	case V_TREE:
		*dst = v_tree( copy_tree( m, cp, src->u.t ) );
		break;
	case V_WEAK:
		/* Nil until the fix-up. */
		dst->tag = V_WEAK;
		dst->u.w = 0;
		target = weak_get( src->u.w );
		if ( target != 0 )
			add_fixup( m, cp, &dst->u.w, target );
		break;
	}
}

static void fill( struct model *m, struct copy *cp, struct obj *o, struct obj *c )
{
	struct el *el;
	int i;

	switch ( o->a.kind ) {
	case K_STRUCT:
		for ( i = 0; i < o->type->nslots; i++ ) {
			copy_value( m, cp, &( (struct sobj*)o )->fields[i],
					&( (struct sobj*)c )->fields[i] );
		}
		break;
	case K_LIST:
	case K_MAP:
		for ( el = ( (struct list*)o )->head; el != 0; el = el->next ) {
			struct el *n = model_alloc( m, K_ELEMENT, sizeof(struct el) );
			n->key = el->key;
			copy_value( m, cp, &el->val, &n->val );
			if ( o->a.kind == K_LIST )
				list_link_tail( (struct list*)c, n );
			else
				map_link( m, (struct map*)c, n, ( (struct list*)c )->tail );
		}
		break;
	default:
		model_bug( m, "a fill of a %s", kind_name( o->a.kind ) );
	}
}

/* The copy of ctx, owned by the caller (refs 1). */
struct obj *fence_copy( struct model *m, struct obj *ctx )
{
	struct copy cp;
	struct obj *root;
	size_t i;

	if ( ctx == 0 )
		return 0;
	alloc_check( m, ctx );

	/* What the declared types show is refused as colm would refuse it, at
	 * compile time. Streams are shared, so they aren't checked. */
	if ( m->fence ) {
		if ( type_can_hold( ctx->type, K_PARSER ) )
			model_refuse( m, "a new parser's context can hold a parser" );
		if ( type_can_hold( ctx->type, K_INPUT ) )
			model_refuse( m, "a new parser's context can hold an input" );
	}

	memset( &cp, 0, sizeof(cp) );
	memset( &m->copy_stats, 0, sizeof(m->copy_stats) );
	ptab_init( m, &cp.memo );

	root = copy_obj( m, &cp, ctx );
	while ( cp.nwork > 0 ) {
		struct obj *c = cp.work[--cp.nwork];
		struct obj *o = cp.work[--cp.nwork];
		fill( m, &cp, o, c );
	}

	/* A weak reference points at the copy of its target, or at a shared
	 * stream, if the copy holds it strongly, and is nil otherwise, parsers and
	 * inputs among them. */
	for ( i = 0; i < cp.nfix; i++ ) {
		uintptr_t got;
		if ( ptab_get( &cp.memo, cp.fix[i].target, &got ) ) {
			*cp.fix[i].cellp = weak_new( m, (struct obj*)got );
			m->copy_stats.weak_fixed += 1;
		}
	}

	m->copy_stats.memo = cp.memo.len;
	ptab_free( m, &cp.memo );
	buf_free( m, cp.work );
	buf_free( m, cp.fix );
	buf_free( m, cp.stack );
	return root;
}
