/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * Trees: copy-on-write values with reference counts, split on write, whose
 * attributes can hold a struct through a pointer tree, as colm's LEL_ID_PTR
 * does.
 */

#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "model.h"

const struct mtype t_ptr = { K_TREE, "ptr", 0, 0, 0, 0, 0 };

/* A node with its kids, its attributes and its text in one allocation. Its
 * refs start at 1, the caller's. */
static struct tree *tree_alloc( struct model *m, const struct mtype *type,
		int nkids, int nattrs, const char *text )
{
	size_t tlen = text != 0 ? strlen( text ) + 1 : 0;
	size_t size = sizeof(struct tree) + ( nkids + nattrs ) * sizeof(struct tree*) + tlen;
	struct tree *t = model_alloc( m, K_TREE, size );

	if ( type->kind != K_TREE )
		model_bug( m, "a tree of a %s type", kind_name( type->kind ) );

	t->type = type;
	t->refs = 1;
	t->nkids = nkids;
	t->nattrs = nattrs;
	t->kids = (struct tree**)( t + 1 );
	t->attrs = t->kids + nkids;
	if ( text != 0 ) {
		t->text = (char*)( t->attrs + nattrs );
		memcpy( t->text, text, tlen );
	}
	return t;
}

struct tree *tree_leaf( struct model *m, const struct mtype *type, const char *text )
{
	return tree_alloc( m, type, 0, type->nslots, text );
}

/* Takes the caller's references to the kids. */
struct tree *tree_node( struct model *m, const struct mtype *type, int nkids, ... )
{
	struct tree *t = tree_alloc( m, type, nkids, type->nslots, 0 );
	va_list args;
	int i;

	va_start( args, nkids );
	for ( i = 0; i < nkids; i++ )
		t->kids[i] = va_arg( args, struct tree* );
	va_end( args );
	return t;
}

/* A pointer tree is never changed once made, so the copies of a tree share
 * it, and a weak one's copies share its cell. */
struct tree *tree_ptr( struct model *m, struct obj *o )
{
	struct tree *t = tree_alloc( m, &t_ptr, 0, 0, 0 );
	t->flags = PT_STRONG;
	obj_upref( m, o );
	t->ptr.o = o;
	return t;
}

struct tree *tree_weak_ptr( struct model *m, struct obj *o )
{
	struct tree *t = tree_alloc( m, &t_ptr, 0, 0, 0 );
	t->flags = PT_WEAK;
	t->ptr.w = weak_new( m, o );
	return t;
}

void tree_upref( struct model *m, struct tree *t )
{
	if ( t != 0 ) {
		alloc_check( m, t );
		t->refs += 1;
	}
}

static void tree_free_node( struct model *m, struct tree *t )
{
	/* A strong pointer tree releases its struct, a weak one frees its cell. */
	if ( t->flags & PT_STRONG )
		obj_downref( m, t->ptr.o );
	else if ( t->flags & PT_WEAK )
		weak_free( m, t->ptr.w );
	model_release( m, t );
}

/* Freeing uses a stack of its own, never C recursion, so a tree a million deep
 * is freed. */
void tree_downref( struct model *m, struct tree *t )
{
	struct tree **stack;
	size_t len = 0, cap = 64;

	if ( t == 0 )
		return;
	alloc_check( m, t );
	if ( t->refs <= 0 )
		model_bug( m, "a downref of a tree with no references" );
	t->refs -= 1;
	if ( t->refs > 0 )
		return;

	stack = malloc( cap * sizeof(struct tree*) );
	stack[len++] = t;
	while ( len > 0 ) {
		struct tree *n = stack[--len];
		int i;
		for ( i = 0; i < n->nkids + n->nattrs; i++ ) {
			struct tree *c = n->kids[i];
			if ( c == 0 )
				continue;
			alloc_check( m, c );
			c->refs -= 1;
			if ( c->refs == 0 ) {
				if ( len == cap ) {
					cap *= 2;
					stack = realloc( stack, cap * sizeof(struct tree*) );
				}
				stack[len++] = c;
			}
		}
		tree_free_node( m, n );
	}
	free( stack );
}

/* If the tree in slot is shared, puts a copy of the node in its place, which
 * shares its kids and attributes, as colm's split_tree() does. */
struct tree *tree_split( struct model *m, struct tree **slot )
{
	struct tree *t = *slot, *n;
	int i;

	alloc_check( m, t );
	if ( t->refs == 1 )
		return t;
	if ( t->flags & ( PT_STRONG | PT_WEAK ) )
		model_bug( m, "a split of a pointer tree" );

	n = tree_alloc( m, t->type, t->nkids, t->nattrs, t->text );
	for ( i = 0; i < t->nkids + t->nattrs; i++ ) {
		n->kids[i] = t->kids[i];
		tree_upref( m, n->kids[i] );
	}
	*slot = n;
	tree_downref( m, t );
	return n;
}

/* For building a tree no one else holds yet. Takes a reference of its own. */
void tree_set_kid( struct model *m, struct tree *t, int i, struct tree *kid )
{
	struct tree *old;
	alloc_check( m, t );
	if ( t->refs != 1 )
		model_bug( m, "tree_set_kid on a shared tree" );
	if ( i < 0 || i >= t->nkids )
		model_bug( m, "tree_set_kid of kid %d of %d", i, t->nkids );
	old = t->kids[i];
	tree_upref( m, kid );
	t->kids[i] = kid;
	tree_downref( m, old );
}

void tree_set_attr( struct model *m, struct tree *t, int i, struct tree *attr )
{
	struct tree *old;
	alloc_check( m, t );
	if ( t->refs != 1 )
		model_bug( m, "tree_set_attr on a shared tree" );
	if ( i < 0 || i >= t->nattrs )
		model_bug( m, "tree_set_attr of attribute %d of %d", i, t->nattrs );
	old = t->attrs[i];
	tree_upref( m, attr );
	t->attrs[i] = attr;
	tree_downref( m, old );
}

struct tree *tree_kid( struct tree *t, int i )
{
	return t != 0 && i >= 0 && i < t->nkids ? t->kids[i] : 0;
}

struct tree *tree_attr( struct tree *t, int i )
{
	return t != 0 && i >= 0 && i < t->nattrs ? t->attrs[i] : 0;
}

/* A pointer tree's struct: for a weak one, its cell's target, or nil. */
struct obj *tree_ptr_get( struct tree *t )
{
	if ( t == 0 )
		return 0;
	if ( t->flags & PT_STRONG )
		return t->ptr.o;
	if ( t->flags & PT_WEAK )
		return weak_get( t->ptr.w );
	return 0;
}

/* Whether a pointer tree is anywhere in t. */
int tree_holds_ptr( struct tree *t )
{
	struct tree **stack;
	size_t len = 0, cap = 64;
	int found = 0;

	if ( t == 0 )
		return 0;

	stack = malloc( cap * sizeof(struct tree*) );
	stack[len++] = t;
	while ( len > 0 && !found ) {
		struct tree *n = stack[--len];
		int i;
		if ( n->flags & ( PT_STRONG | PT_WEAK ) ) {
			found = 1;
			break;
		}
		for ( i = 0; i < n->nkids + n->nattrs; i++ ) {
			if ( n->kids[i] == 0 )
				continue;
			if ( len == cap ) {
				cap *= 2;
				stack = realloc( stack, cap * sizeof(struct tree*) );
			}
			stack[len++] = n->kids[i];
		}
	}
	free( stack );
	return found;
}

/* For the copy: a node of like's type, shape, text and flags, with nothing in
 * its kids, its attributes or its pointer, and refs 0. Each place the copy
 * puts it counts it. */
struct tree *tree_blank( struct model *m, struct tree *like )
{
	struct tree *t = tree_alloc( m, like->type, like->nkids, like->nattrs, like->text );
	t->flags = like->flags;
	t->refs = 0;
	return t;
}
