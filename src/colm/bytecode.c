/*
 * Copyright 2006-2018 Adrian Thurston <thurston@colm.net>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <colm/bytecode.h>

#include <sys/types.h>
#if defined(HAVE_SYS_WAIT_H)
#include <sys/wait.h>
#endif
#include <assert.h>
#include <string.h>
#include <stdbool.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

#include <colm/pool.h>
#include <colm/debug.h>
#include <colm/colm.h>

#include "rterror.h"

#define TRUE_VAL  1
#define FALSE_VAL 0

#if SIZEOF_LONG != 4 && SIZEOF_LONG != 8 
	#error "SIZEOF_LONG contained an unexpected value"
#endif

#define read_byte( i ) do { \
	i = ((uchar) *instr++); \
} while(0)

#define read_half( i ) do { \
	i = ((word_t) *instr++); \
	i |= ((word_t) *instr++) << 8; \
} while(0)

#ifdef DEBUG
#define debug_decl( type, var ) type var
#define debug_read_byte( var ) read_byte( var )
#define debug_read_half( var ) read_half( var )
#else
#define debug_decl( type, var )
#define debug_read_byte( var ) consume_byte()
#define debug_read_half( var ) consume_half()
#endif

/* There are better ways. */
#if SIZEOF_LONG == 4

	#define read_type( type, i ) do { \
		word_t _w; \
		_w = ((word_t) *instr++); \
		_w |= ((word_t) *instr++) << 8; \
		_w |= ((word_t) *instr++) << 16; \
		_w |= ((word_t) *instr++) << 24; \
		i = (type) _w; \
	} while(0)

	#define read_type_p( Type, i, p ) do { \
		i = ((Type)  p[0]); \
		i |= ((Type) p[1]) << 8; \
		i |= ((Type) p[2]) << 16; \
		i |= ((Type) p[3]) << 24; \
	} while(0)

	#define consume_word() instr += 4

#else

	#define read_type( type, i ) do { \
		word_t _w; \
		_w = ((word_t) *instr++); \
		_w |= ((word_t) *instr++) << 8; \
		_w |= ((word_t) *instr++) << 16; \
		_w |= ((word_t) *instr++) << 24; \
		_w |= ((word_t) *instr++) << 32; \
		_w |= ((word_t) *instr++) << 40; \
		_w |= ((word_t) *instr++) << 48; \
		_w |= ((word_t) *instr++) << 56; \
		i = (type) _w; \
	} while(0)

	#define read_type_p( type, i, p ) do { \
		i = ((type)  p[0]); \
		i |= ((type) p[1]) << 8; \
		i |= ((type) p[2]) << 16; \
		i |= ((type) p[3]) << 24; \
		i |= ((type) p[4]) << 32; \
		i |= ((type) p[5]) << 40; \
		i |= ((type) p[6]) << 48; \
		i |= ((type) p[7]) << 56; \
	} while(0)

	#define consume_word() instr += 8
#endif

#define read_tree( i )   read_type( tree_t*, i )
#define read_parser( i ) read_type( parser_t*, i )
#define read_word( i )   read_type( word_t, i )
#define read_stream( i ) read_type( stream_t*, i )
#define read_input( i )  read_type( input_t*, i )

#define read_word_p( i, p ) read_type_p( word_t, i, p )

#define consume_byte() instr += 1
#define consume_half() instr += 2

static void rcode_downref( program_t *prg, tree_t **sp, code_t *instr );

static void make_stdin( program_t *prg )
{
	if ( prg->stdin_val == 0 )
		prg->stdin_val = colm_stream_open_fd( prg, "<stdin>", 0 );
}

static void make_stdout( program_t *prg )
{
	if ( prg->stdout_val == 0 )
		prg->stdout_val = colm_stream_open_fd( prg, "<stdout>", 1 );
}

static void make_stderr( program_t *prg )
{
	if ( prg->stderr_val == 0 )
		prg->stderr_val = colm_stream_open_fd( prg, "<stderr>", 2 );
}

static void flush_stream( program_t *prg, stream_t *stream )
{
	if ( stream != 0 ) {
		struct stream_impl *si = stream->impl;
		si->funcs->flush_stream( prg, si );
	}
}

static void flush_streams( program_t *prg )
{
	flush_stream( prg, prg->stdout_val );
	flush_stream( prg, prg->stderr_val );
}

/* Set once the program is stopping on an error, as runtime_error writes out
 * stdout and stderr. A write that fails then is ignored: the program is
 * stopping anyway, and the message to print is the first one. A C library
 * that keeps the unwritten data after a failed write would otherwise fail the
 * same flush again, and stop again, without end. It is set only on the way to
 * exit, so one flag serves every program in the process. */
static int stopping = 0;

/* Stops the program on an error at run time, such as a pop from an empty
 * list. What the program wrote so far comes out first, then "fatal: " and the
 * message on standard error, and the process exits with status 1. That ends a
 * host program too, unlike an exit in the code colm_run_program runs, which
 * unwinds the VM and returns to the host. An exit in an exported function
 * that the host called ends the process too (see exit_now).
 * Whether an error should unwind the VM instead is still open. Every check
 * that stops the program goes through here, so that is one change. A read or
 * write on a stream that fails comes here from stream.c, through
 * colm_stream_error. */
static void runtime_error( program_t *prg, const char *msg )
{
	stopping = 1;
	flush_streams( prg );
	fatal( "%s\n", msg );
}

/* An attribute is read and set through a tree of the type that declares it,
 * which the instruction names by the id of the type's object. A tree of
 * another type, which an any can put in a variable of the type, keeps other
 * attributes in the slots, or has fewer. A def and its terminal duplicate
 * (_T_) share their object, so a tree of either has the def's attributes. */
static void check_attr_type( program_t *prg, tree_t *obj, half_t obj_id, const char *msg )
{
	if ( prg->rtd->lel_info[obj->id].object_type_id != (long)obj_id )
		runtime_error( prg, msg );
}

/* A read or write on a stream that the system refuses stops the program, with
 * "could not read NAME: REASON" or "could not write NAME: REASON". stream.c
 * calls it right after the call that failed, with that call's errno: the C
 * library forgets the reason after that. While the program is stopping
 * already, it does nothing. The message is never freed: the process ends. */
void colm_stream_error( program_t *prg, const char *what, const char *name, int err )
{
	if ( stopping )
		return;

	const char *reason = strerror( err );
	char *msg = malloc( strlen( what ) + strlen( name ) + strlen( reason ) + 16 );
	sprintf( msg, "could not %s %s: %s", what, name, reason );
	runtime_error( prg, msg );
}

/* Closes every stream the program has open, which writes out what was sent to
 * it. A stream with no file, or one closed already, is passed over. A write
 * that fails stops the program. */
static void close_streams( program_t *prg )
{
	struct colm_struct *s;
	for ( s = prg->heap.head; s != 0; s = s->next ) {
		if ( s->id == prg->rtd->struct_stream_id ) {
			struct stream_impl *si = ((stream_t*)s)->impl;
			si->funcs->close_stream( prg, si );
		}
	}
}

/* Ends the process at once: exit_hard does, and so does an exit in an
 * exported function that the host called, which the VM can't unwind back to
 * the host. What the program wrote to stdout and stderr comes out first, then
 * every stream it left open is closed, as colm_delete_program would close it.
 * A write that fails stops the program with status 1 instead. */
static void exit_now( program_t *prg )
{
	flush_streams( prg );
	close_streams( prg );
	exit( prg->exit_status );
}

/* A pop from a nil or empty list stops the program. */
static void pop_check( program_t *prg, list_t *list )
{
	if ( list == 0 )
		runtime_error( prg, "pop from a nil list" );
	if ( list->list_len == 0 )
		runtime_error( prg, "pop from an empty list" );
}

/* The count of the for loops over the list or the map that a loop's
 * iterator is over. */
static long *loop_count( program_t *prg, generic_iter_t *iter )
{
	struct generic_info *gi = &prg->rtd->generic_info[iter->generic_id];
	if ( gi->type == GEN_MAP )
		return &((map_t*)iter->container)->loops;
	return &((list_t*)iter->container)->loops;
}

/* A change to a list or a map that a for loop is over stops the program,
 * since the loop would go on from an element the change took out, and may
 * have freed. The undo of a change stops the same way. */
static void list_change_check( program_t *prg, list_t *list, int undo )
{
	if ( list->loops > 0 ) {
		runtime_error( prg, undo ?
				"backing up over a change to a list a loop is over" :
				"changing a list a loop is over" );
	}
}

static void map_change_check( program_t *prg, map_t *map, int undo )
{
	if ( map->loops > 0 ) {
		runtime_error( prg, undo ?
				"backing up over a change to a map a loop is over" :
				"changing a map a loop is over" );
	}
}

/* Frees the struct of a list's or a map's element that nothing holds any
 * more. colm_struct_delete() downrefs its trees: its value, and a map
 * element's key. */
static void el_free( program_t *prg, tree_t **sp, struct colm_struct *s )
{
	colm_struct_delete( prg, sp, s );
}

/* The location a reduction action reads with @N or @name, for the commit
 * code. A def's tokens are gone once its own reduction has run, unless the
 * host keeps them with colm_set_reduce_clean( prg, 0 ), and a def that matched
 * nothing never had any. With no location, the program stops, with msg. */
location_t *colm_reduce_loc( program_t *prg, location_t *loc, const char *msg )
{
	if ( loc == 0 )
		runtime_error( prg, msg );
	return loc;
}

/* The tree a C++ host reads from, through the code colm writes for -e and -x
 * or through colmex.h, as in a child of an exported global. It gives back the
 * tree. A nil tree stops the program, with msg, as the same read stops it in
 * the program. */
tree_t *colm_host_tree( program_t *prg, tree_t *tree, const char *msg )
{
	if ( tree == 0 )
		runtime_error( prg, msg );
	return tree;
}

/* A send to a nil parser stops the program. So does a send to a parser whose
 * parse is stopped for an action of it to run, from that action, a function
 * it calls or a parse it sends to: it would start a second parse of the
 * parser, over the one waiting. */
static void parser_check( program_t *prg, parser_t *parser )
{
	if ( parser == 0 )
		runtime_error( prg, "send to a nil parser" );
	if ( parser->pda_run->suspended )
		runtime_error( prg, "send to a parser while one of its actions runs" );
}

static void colm_parser_set_context( program_t *prg, tree_t **sp, parser_t *parser, struct_t *val )
{
	parser->pda_run->context = val;
}

/* The context that a context variable is used through: the context of the
 * parse whose action runs. Id is the id of the variable's context struct, which
 * the parse's context must have, or 0 for this, which is the parse's context,
 * whatever it is. The program stops outside a parse, in a parse with no
 * context, and in a parse whose context is another struct. */
static struct_t *parse_context( program_t *prg, execution_t *exec, short id, int writing )
{
	if ( exec->parser == 0 ) {
		runtime_error( prg, writing ?
				"writing a context variable outside a parse" :
				"reading a context variable outside a parse" );
	}

	struct_t *context = exec->parser->pda_run->context;
	if ( id != 0 && context == 0 ) {
		runtime_error( prg, writing ?
				"writing a context variable in a parse with no context" :
				"reading a context variable in a parse with no context" );
	}
	if ( id != 0 && context->id != id ) {
		runtime_error( prg, writing ?
				"writing a context variable in a parse with another context" :
				"reading a context variable in a parse with another context" );
	}

	return context;
}

static head_t *tree_to_str_xml( program_t *prg, tree_t **sp, tree_t *tree, int trim, int attrs )
{
	/* Collect the tree data. */
	str_collect_t collect;
	init_str_collect( &collect );

	colm_print_tree_collect_xml( prg, sp, &collect, tree, trim );

	/* Set up the input stream. */
	head_t *ret = string_alloc_full( prg, collect.data, collect.length );

	str_collect_destroy( &collect );

	return ret;
}

static head_t *tree_to_str_xml_ac( program_t *prg, tree_t **sp, tree_t *tree, int trim, int attrs )
{
	/* Collect the tree data. */
	str_collect_t collect;
	init_str_collect( &collect );

	colm_print_tree_collect_xml_ac( prg, sp, &collect, tree, trim );

	/* Set up the input stream. */
	head_t *ret = string_alloc_full( prg, collect.data, collect.length );

	str_collect_destroy( &collect );

	return ret;
}

static head_t *tree_to_str_postfix( program_t *prg, tree_t **sp, tree_t *tree, int trim, int attrs )
{
	/* Collect the tree data. */
	str_collect_t collect;
	init_str_collect( &collect );

	colm_postfix_tree_collect( prg, sp, &collect, tree, trim );

	/* Set up the input stream. */
	head_t *ret = string_alloc_full( prg, collect.data, collect.length );

	str_collect_destroy( &collect );

	return ret;
}

static word_t stream_append_text( program_t *prg, tree_t **sp, input_t *dest, tree_t *input, int trim )
{
	long length = 0;
	struct input_impl *impl = input_to_impl( dest );

	if ( input->id == LEL_ID_PTR ) {
		assert(false);
	}
	else {
		/* Collect the tree data. */
		str_collect_t collect;
		init_str_collect( &collect );
		colm_print_tree_collect( prg, sp, &collect, input, trim );

		/* Load it into the input. */
		impl->funcs->append_data( prg, impl, colm_alph_from_cstr( collect.data ), collect.length );
		length = collect.length;
		str_collect_destroy( &collect );
	}

	return length;
}

static word_t stream_append_tree( program_t *prg, tree_t **sp, input_t *dest, tree_t *to_append )
{
	long length = 0;
	struct input_impl *impl = input_to_impl( dest );

	if ( to_append->id == LEL_ID_PTR ) {
		assert(false);
	}
	else if ( to_append->id == LEL_ID_STR ) {
		/* Collect the tree data. */
		str_collect_t collect;
		init_str_collect( &collect );
		colm_print_tree_collect( prg, sp, &collect, to_append, false );

		/* Load it into the to_append. */
		impl->funcs->append_data( prg, impl, colm_alph_from_cstr( collect.data ), collect.length );
		length = collect.length;
		str_collect_destroy( &collect );
	}
	else {
		colm_tree_upref( prg, to_append );
		impl->funcs->append_tree( prg, impl, to_append );
	}

	return length;
}

static word_t stream_append_stream( program_t *prg, tree_t **sp, input_t *dest, stream_t *stream )
{
	long length = 0;

	struct input_impl *impl = input_to_impl( dest );
	impl->funcs->append_stream( prg, impl, stream );

	return length;
}

static void stream_undo_append_text( program_t *prg, tree_t **sp,
		struct input_impl *is, long length )
{
	is->funcs->undo_append_data( prg, sp, is, length );
}

static void stream_undo_append_tree( program_t *prg, tree_t **sp,
		struct input_impl *is, tree_t *input, long length )
{
	if ( input->id == LEL_ID_PTR )
		assert(false);
	else if ( input->id == LEL_ID_STR )
		is->funcs->undo_append_data( prg, sp, is, length );
	else {
		tree_t *tree = is->funcs->undo_append_tree( prg, sp, is );
		colm_tree_downref( prg, sp, tree );
	}
}

static void stream_undo_append_stream( program_t *prg, tree_t **sp, struct input_impl *is,
		tree_t *input, long length )
{
	is->funcs->undo_append_stream( prg, sp, is );
}

/* A pull of a negative length, of more than INT_MAX characters, which
 * get_data() can't take, or of more than the input has, stops the program. */
static tree_t *stream_pull_bc( program_t *prg, tree_t **sp, struct pda_run *pda_run,
		input_t *input, tree_t *length )
{
	long len = ((long)length);
	if ( len < 0 )
		runtime_error( prg, "pull of a negative length" );
	if ( len > INT_MAX )
		runtime_error( prg, "pull of a length too large" );
	struct input_impl *impl = input_to_impl( input );
	head_t *tokdata = colm_stream_pull( prg, sp, pda_run, impl, len );
	if ( tokdata->length < len )
		runtime_error( prg, "pull past the end of the input" );
	return construct_string( prg, tokdata );
}

static void undo_stream_pull( struct colm_program *prg, struct input_impl *is,
		const char *data, long length )
{
	//debug( REALM_PARSE, "undoing stream pull\n" );
	is->funcs->undo_consume_data( prg, is, colm_alph_from_cstr( data ), length );
}

static void undo_pull( program_t *prg, input_t *input, tree_t *str )
{
	struct input_impl *impl = input_to_impl( input );
	const char *data = string_data( ( (str_t*)str )->value );
	long length = string_length( ( (str_t*)str )->value );

	/* A pull of nothing took nothing, so there is nothing to give back. */
	if ( length > 0 )
		undo_stream_pull( prg, impl, data, length );
}

/* The stream counterpart of colm_stream_pull, which pulls from an input. A
 * stream is never pulled from for a parser, so there is no pda_run. */
static head_t *stream_impl_pull( program_t *prg, struct stream_impl *si, long length )
{
	head_t *head = init_str_space( length );
	alph_t *dest = (alph_t*)head->data;

	length = si->funcs->get_data( prg, si, dest, length );
	head->length = length;
	location_t *loc = location_allocate( prg );
	si->funcs->consume_data( prg, si, length, loc );
	head->location = loc;

	return head;
}

/* A pull of a negative length, of more than INT_MAX characters, which
 * get_data() can't take, or of more than the stream has, stops the program. */
static tree_t *stream_pull_stream_bc( program_t *prg, stream_t *stream, tree_t *length )
{
	long len = ((long)length);
	if ( len < 0 )
		runtime_error( prg, "pull of a negative length" );
	if ( len > INT_MAX )
		runtime_error( prg, "pull of a length too large" );
	head_t *tokdata = stream_impl_pull( prg, stream_to_impl( stream ), len );
	if ( tokdata->length < len )
		runtime_error( prg, "pull past the end of the stream" );
	return construct_string( prg, tokdata );
}

static void undo_pull_stream( program_t *prg, stream_t *stream, tree_t *str )
{
	struct stream_impl *si = stream_to_impl( stream );
	const char *data = string_data( ( (str_t*)str )->value );
	long length = string_length( ( (str_t*)str )->value );
	si->funcs->undo_consume_data( prg, si, colm_alph_from_cstr( data ), length );
}

static void input_push_text( struct colm_program *prg, struct input_impl *is,
		struct colm_location *loc, const char *data, long length )
{
	is->funcs->prepend_data( prg, is, loc, colm_alph_from_cstr( data ), length );
}

static void colm_stream_push_tree( struct colm_program *prg, struct input_impl *is,
		tree_t *tree, int ignore )
{
	is->funcs->prepend_tree( prg, is, tree, ignore );
}

/* A push onto a nil input, or of a nil tree, stops the program. */
static long input_push( program_t *prg, tree_t **sp, input_t *input, tree_t *tree, int ignore )
{
	if ( input == 0 )
		runtime_error( prg, "pushing onto a nil input" );
	if ( tree == 0 ) {
		runtime_error( prg, ignore ?
				"pushing a nil tree as ignored text" :
				"pushing a nil tree" );
	}

	struct input_impl *in = input_to_impl( input );
	long length = -1;
	if ( tree->id == LEL_ID_PTR ) {
		assert(false);
	}
	else if ( tree->id == LEL_ID_STR ) {
		/* This should become a compile error. If it's text, it's up to the
		 * scanner to decide. Want to force it then send a token. */
		assert( !ignore );
			
		/* Collect the tree data. */
		str_collect_t collect;
		init_str_collect( &collect );
		colm_print_tree_collect( prg, sp, &collect, tree, false );

		input_push_text( prg, in, tree->tokdata->location, collect.data, collect.length );
		length = collect.length;
		str_collect_destroy( &collect );
	}
	else {
		colm_tree_upref( prg, tree );
		colm_stream_push_tree( prg, in, tree, ignore );
	}

	return length;
}

static void input_undo_push( program_t *prg, tree_t **sp, struct input_impl *is, long length )
{
	if ( length < 0 ) {
		tree_t *tree = is->funcs->undo_prepend_tree( prg, sp, is );
		colm_tree_downref( prg, sp, tree );
	}
	else {
		is->funcs->undo_prepend_data( prg, sp, is, length );
	}
}

static void input_push_stream( program_t *prg, tree_t **sp,
		struct input_impl *in, stream_t *stream )
{
	in->funcs->prepend_stream( prg, in, stream );
}

static void input_undo_push_stream( program_t *prg, tree_t **sp, struct input_impl *is )
{
	is->funcs->undo_prepend_stream( prg, sp, is );
}

static void set_local( execution_t *exec, long field, tree_t *tree )
{
	if ( tree != 0 )
		assert( tree->refs >= 1 );
	vm_set_local( exec, field, tree );
}

static tree_t *get_local_split( program_t *prg, execution_t *exec, long field )
{
	tree_t *val = vm_get_local( exec, field );
	tree_t *split = split_tree( prg, val );
	vm_set_local( exec, field, split );
	return split;
}

/* Gives the tree in a struct's field, or a global, ready to write: copied
 * first if it is shared, as get_local_split does for a local. */
static tree_t *get_struct_split( program_t *prg, struct_t *obj, long field )
{
	tree_t *val = colm_struct_get_field( obj, tree_t*, field );
	tree_t *split = split_tree( prg, val );
	colm_struct_set_field( obj, tree_t*, field, split );
	return split;
}

/* Reads the child table that follows a RHS_VAL instruction: a count, then a
 * production number and a child position for each production that has the
 * child. Gives the child's position in the production of obj, or -1 if that
 * production doesn't have the child, and moves past the table. */
static long rhs_val_pos( tree_t *obj, code_t **pinstr )
{
	code_t *instr = *pinstr;
	long pos = -1;
	int i;
	uchar len;

	read_byte( len );
	for ( i = 0; i < len; i++ ) {
		uchar prod_num, child_num;
		read_byte( prod_num );
		read_byte( child_num );
		if ( pos < 0 && obj->prod_num == prod_num )
			pos = child_num;
	}

	*pinstr = instr;
	return pos;
}

/* Gives obj's child at pos, ready to write: copied first if it is shared, as
 * get_field_split does for an attribute. */
static tree_t *get_rhs_el_split( program_t *prg, tree_t *obj, long pos )
{
	kid_t *kid = get_rhs_el_kid( prg, obj, pos );
	tree_t *split = split_tree( prg, kid->tree );
	kid->tree = split;
	return split;
}

/* Says whether a ref, or a loop's current position, names a child of a
 * tree, which can't be nil, and not an attribute, a local or a copy, which
 * can. The refs above it with the same kid, which IN_REF_FROM_REF and the
 * loops' refs to their current position make, name the same slot. The one
 * above those holds the parent: the slot is an attribute if it is one of
 * the parent's attribute kids, and a child otherwise. With no parent, the
 * slot is a local or a copy. */
static int ref_names_child( program_t *prg, const ref_t *ref )
{
	const ref_t *up = ref->next;
	while ( up != 0 && up->kid == ref->kid )
		up = up->next;

	if ( up == 0 || up->kid == 0 || up->kid->tree == 0 )
		return 0;

	tree_t *parent = up->kid->tree;
	long object_length = prg->rtd->lel_info[parent->id].object_length;
	kid_t *attr = tree_attr( prg, parent );
	long a;
	for ( a = 0; a < object_length && attr != 0; a++, attr = attr->next ) {
		if ( attr == ref->kid )
			return 0;
	}

	return 1;
}

/* Releases the values a frame holds in its locals and arguments. Every way
 * of leaving a frame does this, once the frame's loops are ended: the end of
 * a loop, or the unwind code a return or an exit runs, ends its iterator. */
static void release_locals( program_t *prg, tree_t **sp, tree_t **frame,
		struct frame_info *fi )
{
	tree_t **call_args = (tree_t**)frame[FR_CA];
	long i;
	for ( i = fi->locals_len-1; i >= 0; i-- ) {
		if ( fi->locals[i].type == LI_Tree ) {
			long o = fi->locals[i].offset;
			debug( prg, REALM_BYTECODE, "local tree downref: %ld\n", o );
			tree_t *tree = o >= FR_AA ? call_args[o - FR_AA] : frame[o];
			colm_tree_downref( prg, sp, tree );
		}
		else if ( fi->locals[i].type == LI_Weak ) {
			long o = fi->locals[i].offset;
			debug( prg, REALM_BYTECODE, "local weak free: %ld\n", o );
			tree_t *weak = o >= FR_AA ? call_args[o - FR_AA] : frame[o];
			colm_weak_free( prg, (struct colm_weak*)weak );
		}
	}
}

/* Moves past the unwind code at instr: its length, then the code. */
static code_t *skip_unwind( code_t *instr )
{
	short unwind_len;
	read_half( unwind_len );
	instr += unwind_len;
	return instr;
}

/* Pops a call frame, once its values are released, as IN_RET does. Gives the
 * instruction after the call, which is the call's unwind code. The arguments
 * IN_PREP_ARGS pushed for the call are its to pop, as the code after the call
 * pops them when it returns: the refs of the call's ref arguments and its
 * copies lie on them. */
static code_t *pop_call_frame( program_t *prg, execution_t *exec, tree_t ***psp,
		struct frame_info *fi )
{
	tree_t **sp = *psp;

	vm_popn( fi->frame_size );

	exec->frame_id = vm_pop_type(long);
	exec->frame_ptr = vm_pop_type(tree_t**);
	code_t *instr = vm_pop_type(code_t*);

	tree_t *ret_val = vm_pop_tree();
	vm_pop_value();

	if ( fi->ret_tree )
		colm_tree_downref( prg, sp, ret_val );

	*psp = sp;
	return instr;
}

/* Whether the runtime checks colm's record of the words under each call: in
 * a DEBUG build always, and otherwise when COLM_LEAK_CHECK is set, as the
 * test harness sets it. -1 until it is read. */
static int check_words = -1;

static int checking_words( void )
{
	if ( check_words < 0 ) {
#if DEBUG
		check_words = 1;
#else
		check_words = getenv( "COLM_LEAK_CHECK" ) != 0;
#endif
	}
	return check_words;
}

/* How many words lie from sp up to base, which a frame below holds. Since the
 * frame was pushed, the stack may have gone on into newer blocks. */
static long words_to( program_t *prg, tree_t **sp, tree_t **base )
{
	if ( base >= prg->sb_beg && base <= prg->sb_end )
		return base - sp;

	long words = prg->sb_end - sp;
	struct stack_block *b = prg->stack_block->next;
	while ( b != 0 ) {
		tree_t **top = b->data + b->offset;
		if ( base >= top && base <= b->data + b->len )
			return words + ( base - top );
		words += b->len - b->offset;
		b = b->next;
	}

	assert( false );
	return -1;
}

/* Checks colm's record of the words that an expression, and a call's own
 * arguments, leave under a call, a parse or an exit: count words lie on what
 * the innermost loop of the frame left, which loop, the instruction that ends
 * it, names, with its iterator at field. The stack's height at the start of a
 * loop's body is the iterator's root_size and yield_size. With no loop, they
 * lie on the frame's locals, which end at frame_ptr - frame_size. A word the
 * record misses would make an unwind pop the wrong words. */
static void check_expr_words( program_t *prg, execution_t *exec, tree_t **sp,
		half_t count, half_t loop, short field )
{
	void *mem = vm_get_plocal( exec, field );
	long found = -1;
	switch ( loop ) {
		case IN_TRITER_UNWIND: {
			tree_iter_t *iter = mem;
			found = vm_ssize() - ( iter->root_size + iter->yield_size );
			break;
		}
		case IN_REV_TRITER_UNWIND: {
			rev_tree_iter_t *iter = mem;
			found = vm_ssize() - ( iter->root_size + iter->yield_size );
			break;
		}
		case IN_GEN_ITER_UNWIND: {
			generic_iter_t *iter = mem;
			found = vm_ssize() - ( iter->root_size + iter->yield_size );
			break;
		}
		case IN_UITER_UNWIND: {
			/* The local holds a pointer to the iterator. */
			user_iter_t *uiter = *(user_iter_t**) mem;
			found = vm_ssize() - ( uiter->root_size + uiter->yield_size );
			break;
		}
		case 0: {
			/* In the iterator's own frame, exec->frame_id is the loop's. */
			long frame_id = exec->frame_id;
			if ( exec->iframe_ptr != 0 && exec->frame_ptr == exec->iframe_ptr ) {
				user_iter_t *uiter = (user_iter_t*) vm_plocal_iframe( IFR_AA );
				frame_id = uiter->frame_id;
			}

			struct frame_info *fi = &prg->rtd->frame_info[frame_id];
			found = words_to( prg, sp, exec->frame_ptr - fi->frame_size );
			break;
		}
		default:
			assert( false );
	}

	if ( found != (long)count ) {
		static char msg[128];
		sprintf( msg, "colm's record of the words under a call is wrong: "
				"%ld recorded, %ld found", (long)count, found );
		runtime_error( prg, msg );
	}
}

/* At a call of a function colm compiled: instr is at the call's unwind code,
 * which begins with IN_EXPR_WORDS, since the call's arguments are always
 * under its frame. What lies on the stack now is what an unwind through the
 * call meets once the frame is popped. */
static void check_call_words( program_t *prg, execution_t *exec, tree_t **sp,
		code_t *instr )
{
	short unwind_len;
	half_t count, loop;
	short field;

	read_half( unwind_len );
	assert( unwind_len > 0 && *instr == IN_EXPR_WORDS );
	instr += SIZEOF_CODE;
	read_half( count );
	read_half( loop );
	read_half( field );

	check_expr_words( prg, exec, sp, count, loop, field );
}

/* Ends a user iterator that is suspended at a yield. From there, it runs the
 * unwind code of each frame, which ends the frame's loops, then releases the
 * frame's values and pops it, up to the iterator's own frame, where the walk
 * always ends. Then it releases that frame's values, and pops it and the
 * iterator.
 *
 * A call inside an expression has words of the expression under it. Its
 * unwind code pops each as what it is, as colm's record of them says, then
 * ends the frame's loops as at any other call. So nothing is lost. */
static void uiter_teardown( program_t *prg, execution_t *exec, tree_t ***psp,
		user_iter_t *uiter )
{
	if ( uiter == 0 || (int)uiter->type == 0 )
		return;

	tree_t **sp = *psp;

	/* We should always be coming from a yield. The current stack size will be
	 * nonzero and the stack size in the iterator will be correct. */
	assert( uiter->yield_size == (vm_ssize() - uiter->root_size) );

	/* The unwind code runs in the iterator's frames. */
	tree_t **frame_ptr = exec->frame_ptr;
	tree_t **iframe_ptr = exec->iframe_ptr;
	long frame_id = exec->frame_id;
	tree_t **call_args = exec->call_args;

	tree_t **iframe = &uiter->stack_root[-IFR_AA];
	code_t *instr = uiter->resume;
	exec->frame_ptr = uiter->frame;
	exec->iframe_ptr = iframe;

	/* Suspended in a function the iterator called: IN_YIELD kept its frame
	 * id on the top of the stack. */
	if ( exec->frame_ptr != iframe )
		exec->frame_id = vm_pop_type( long );

	while ( true ) {
		short unwind_len;
		read_half( unwind_len );

		if ( unwind_len != 0 )
			sp = colm_execute_code( prg, exec, sp, instr );

		if ( exec->frame_ptr == iframe )
			break;

		struct frame_info *fi = &prg->rtd->frame_info[exec->frame_id];
		release_locals( prg, sp, exec->frame_ptr, fi );
		instr = pop_call_frame( prg, exec, &sp, fi );
	}

	/* The iterator's own frame, the one IN_UITER_CREATE pushed after the
	 * iterator, where the walk ends. */
	release_locals( prg, sp, iframe, &prg->rtd->frame_info[uiter->frame_id] );

	vm_popn( vm_ssize() - uiter->root_size );
	vm_popn( sizeof(user_iter_t) / sizeof(word_t) );
	uiter->type = 0;

	exec->frame_ptr = frame_ptr;
	exec->iframe_ptr = iframe_ptr;
	exec->frame_id = frame_id;
	exec->call_args = call_args;

	*psp = sp;
}

static tree_t *construct_arg0( program_t *prg, int argc, const char **argv, const int *argl )
{
	tree_t *arg0 = 0;
	if ( argc > 0 ) {
		const char *argv0 = argv[0];
		size_t len = argl != 0 ? argl[0] : strlen( argv[0] );
		head_t *head = colm_string_alloc_pointer( prg, argv0, len );
		arg0 = construct_string( prg, head );
		colm_tree_upref( prg, arg0 );
	}
	return arg0;
}

static list_t *construct_argv( program_t *prg, int argc, const char **argv, const int *argl )
{
	list_t *list = (list_t*)colm_construct_generic( prg, prg->rtd->argv_generic_id, 0 );
	int i;
	for ( i = 1; i < argc; i++ ) {
		size_t len = argl != 0 ? argl[i] : strlen(argv[i]);
		const char *argv_i = argv[i];
		head_t *head = colm_string_alloc_pointer( prg, argv_i, len );
		tree_t *arg = construct_string( prg, head );
		colm_tree_upref( prg, arg );

		struct_t *strct = colm_struct_new_el( prg, prg->rtd->argv_el_id );
		colm_struct_set_field( strct, tree_t*, 0, arg );
		list_el_t *list_el = colm_struct_get_addr( strct, list_el_t*, 1 );
		colm_list_append( list, list_el );
	}
	
	return list;
}


static list_t *construct_stds( program_t *prg )
{
	make_stdout( prg );

	list_t *list = (list_t*)colm_construct_generic( prg, prg->rtd->stds_generic_id, 0 );

	struct_t *strct = colm_struct_new_el( prg, prg->rtd->stds_el_id );
	colm_struct_set_field( strct, stream_t*, 0, prg->stdout_val );
	list_el_t *list_el = colm_struct_get_addr( strct, list_el_t*, 1 );
	colm_list_append( list, list_el );
	
	return list;
}

/*
 * Execution environment
 */

void colm_rcode_downref_all( program_t *prg, tree_t **sp, struct rt_code_vect *rev )
{
	while ( rev->tab_len > 0 ) {
		/* Read the length */
		code_t *prcode = rev->data + rev->tab_len - SIZEOF_WORD;
		word_t len;
		read_word_p( len, prcode );

		/* Find the start of block. */
		long start = rev->tab_len - len - SIZEOF_WORD;
		prcode = rev->data + start;

		/* Execute it. */
		rcode_downref( prg, sp, prcode );

		/* Backup over it. */
		rev->tab_len -= len + SIZEOF_WORD;
	}
}

static code_t *pcr_call( program_t *prg, execution_t *exec, tree_t ***psp, code_t *instr, parser_t *parser )
{
	tree_t **sp = *psp;

	int frame_size = 0;
	if ( parser->pda_run->frame_id >= 0 )  {
		struct frame_info *fi = &prg->rtd->frame_info[parser->pda_run->frame_id];
		frame_size = fi->frame_size;
	}

	vm_contiguous( 8 + frame_size );

	vm_push_type( tree_t**, exec->frame_ptr );
	vm_push_type( tree_t**, exec->iframe_ptr );
	vm_push_type( long, exec->frame_id );
	vm_push_type( word_t, exec->steps );
	vm_push_type( word_t, exec->pcr );
	vm_push_parser( exec->parser );
	vm_push_type( word_t, exec->WV );

	/* Return back to this instruction. We are alternating between
	 * parsing and calling instructions. */
	code_t *return_to = instr - SIZEOF_CODE;
	vm_push_type( code_t*, return_to );

	exec->frame_ptr = 0;
	exec->iframe_ptr = 0;
	exec->frame_id = 0;
	exec->steps = 0;
	exec->parser = parser;

	instr = parser->pda_run->code;
	exec->WV = 1;

	exec->frame_id = parser->pda_run->frame_id;

	if ( parser->pda_run->frame_id >= 0 )  {
		struct frame_info *fi = &prg->rtd->frame_info[parser->pda_run->frame_id];

		exec->frame_ptr = vm_ptop();
		vm_pushn( fi->frame_size );
		memset( vm_ptop(), 0, sizeof(word_t) * fi->frame_size );
	}

	*psp = sp;
	return instr;
}

/* Pop what pcr_call pushed under the code's frame, restoring the code that
 * called the parser. Returns the instruction to go back to. */
static code_t *pcr_return( program_t *prg, execution_t *exec, tree_t ***psp )
{
	tree_t **sp = *psp;

	code_t *instr = vm_pop_type(code_t*);

	exec->WV =         vm_pop_type(word_t);
	exec->parser =     vm_pop_parser();
	exec->pcr =        vm_pop_type(word_t);
	exec->steps =      vm_pop_type(word_t);
	exec->frame_id =   vm_pop_type(long);
	exec->iframe_ptr = vm_pop_type(tree_t**);
	exec->frame_ptr =  vm_pop_type(tree_t**);

	*psp = sp;
	return instr;
}

void colm_execute( program_t *prg, execution_t *exec, code_t *code )
{
	tree_t **sp = prg->stack_root;

	struct frame_info *fi = &prg->rtd->frame_info[prg->rtd->root_frame_id];

	/* Set up the stack as if we have 
	 * called. We allow a return value. */

	long stretch = FR_AA + fi->frame_size;
	vm_contiguous( stretch );

	vm_push_tree( 0 );
	vm_push_tree( 0 ); 
	vm_push_tree( 0 );
	vm_push_tree( 0 );
	vm_push_tree( 0 );

	exec->frame_ptr = vm_ptop();
	vm_pushn( fi->frame_size );
	memset( vm_ptop(), 0, sizeof(word_t) * fi->frame_size );

	/* Execution loop. */
	sp = colm_execute_code( prg, exec, sp, code );

	release_locals( prg, sp, exec->frame_ptr, fi );
	vm_popn( fi->frame_size );

	vm_pop_ignore();
	vm_pop_ignore();
	colm_tree_downref( prg, sp, prg->return_val );
	prg->return_val = vm_pop_tree();
	vm_pop_ignore();

	prg->stack_root = sp;
}

tree_t *colm_run_func( struct colm_program *prg, int frame_id,
		const char **params, int param_count )
{
	/* Make the arguments available to the program. */
	prg->argc = 0;
	prg->argv = 0;
	prg->argl = 0;

	execution_t execution;
	memset( &execution, 0, sizeof(execution) );

	tree_t **sp = prg->stack_root;

	struct frame_info *fi = &prg->rtd->frame_info[frame_id];
	code_t *code = fi->codeWC;

	vm_pushn( param_count );
	execution.call_args = vm_ptop();
	memset( vm_ptop(), 0, sizeof(word_t) * param_count );

	int p;
	for ( p = 0; p < param_count; p++ ) {
		if ( params[p] == 0 ) {
			((value_t*)execution.call_args)[p] = 0;
		}
		else {
			const char *param_p = params[p];
			size_t param_len = strlen(params[p]);
			head_t *head = colm_string_alloc_pointer( prg, param_p, param_len );
			tree_t *tree = construct_string( prg, head );
			colm_tree_upref( prg, tree );
			((tree_t**)execution.call_args)[p] = tree;
		}
	}

	long stretch = FR_AA + fi->frame_size;
	vm_contiguous( stretch );

	/* Set up the stack as if we have called. We allow a return value. */
	vm_push_tree( (tree_t*)execution.call_args );
	vm_push_tree( 0 ); 
	vm_push_tree( 0 );
	vm_push_tree( 0 );
	vm_push_tree( 0 );

	execution.frame_id = frame_id;
	execution.export_call = 1;

	execution.frame_ptr = vm_ptop();
	vm_pushn( fi->frame_size );
	memset( vm_ptop(), 0, sizeof(word_t) * fi->frame_size );

	/* Execution loop. */
	sp = colm_execute_code( prg, &execution, sp, code );

	colm_tree_downref( prg, sp, prg->return_val );
	prg->return_val = execution.ret_val;

	vm_popn( param_count );
	
	assert( sp == prg->stack_root );

	return prg->return_val;
};

int colm_make_reverse_code( struct pda_run *pda_run )
{
	struct rt_code_vect *reverse_code = &pda_run->reverse_code;
	struct rt_code_vect *rcode_collect = &pda_run->rcode_collect;

	/* Do we need to revert the left hand side? */

	/* Check if there was anything generated. */
	if ( rcode_collect->tab_len == 0 )
		return false;

	if ( pda_run->rc_block_count == 0 ) {
		/* One reverse code run for the DECK terminator. */
		append_code_val( reverse_code, IN_PCR_END_DECK );
		append_code_val( reverse_code, IN_PCR_RET );
		append_word( reverse_code, 2 );
		pda_run->rc_block_count += 1;
		colm_increment_steps( pda_run );
	}

	long start_length = reverse_code->tab_len;

	/* Go backwards, group by group, through the reverse code. Push each group
	 * to the global reverse code stack. */
	code_t *p = rcode_collect->data + rcode_collect->tab_len;
	while ( p != rcode_collect->data ) {
		p--;
		long len = *p;
		p = p - len;
		append_code_vect( reverse_code, p, len );
	}

	/* Stop, then place a total length in the global stack. */
	append_code_val( reverse_code, IN_PCR_RET );
	long length = reverse_code->tab_len - start_length;
	append_word( reverse_code, length );

	/* Clear the revere code buffer. */
	rcode_collect->tab_len = 0;

	pda_run->rc_block_count += 1;
	colm_increment_steps( pda_run );

	return true;
}

void colm_transfer_reverse_code( struct pda_run *pda_run, parse_tree_t *parse_tree )
{
	if ( pda_run->rc_block_count > 0 ) {
		//debug( REALM_PARSE, "attaching reverse code to token\n" );
		parse_tree->flags |= PF_HAS_RCODE;
		pda_run->rc_block_count = 0;
	}
}

static void rcode_unit_term( execution_t *exec )
{
	append_code_val( &exec->parser->pda_run->rcode_collect, exec->rcode_unit_len );
	exec->rcode_unit_len = 0;
}

static void rcode_unit_start( execution_t *exec )
{
	exec->rcode_unit_len = 0;
}

static void rcode_code( execution_t *exec, const code_t code )
{
	append_code_val( &exec->parser->pda_run->rcode_collect, code );
	exec->rcode_unit_len += SIZEOF_CODE;
}

static void rcode_half( execution_t *exec, const half_t half )
{
	append_half( &exec->parser->pda_run->rcode_collect, half );
	exec->rcode_unit_len += SIZEOF_HALF;
}

static void rcode_word( execution_t *exec, const word_t word )
{
	append_word( &exec->parser->pda_run->rcode_collect, word );
	exec->rcode_unit_len += SIZEOF_WORD;
}

code_t *colm_pop_reverse_code( struct rt_code_vect *all_rev )
{
	/* Read the length */
	code_t *prcode = all_rev->data + all_rev->tab_len - SIZEOF_WORD;
	word_t len;
	read_word_p( len, prcode );

	/* Find the start of block. */
	long start = all_rev->tab_len - len - SIZEOF_WORD;
	prcode = all_rev->data + start;

	/* Backup over it. */
	all_rev->tab_len -= len + SIZEOF_WORD;
	return prcode;
}

tree_t **colm_execute_code( program_t *prg, execution_t *exec, tree_t **sp, code_t *instr )
{
	/* When we exit we are going to verify that we did not eat up any stack
	 * space. */
#ifndef NDEBUG
	tree_t **root = sp;
#endif
	code_t c;

again:
	c = *instr++;
	//debug( REALM_BYTECODE, "--in 0x%x\n", c );

	switch ( c ) {
		case IN_RESTORE_LHS: {
			tree_t *restore;
			read_tree( restore );

			debug( prg, REALM_BYTECODE, "IN_RESTORE_LHS\n" );
			colm_tree_downref( prg, sp, exec->parser->pda_run->parse_input->shadow->tree );
			exec->parser->pda_run->parse_input->shadow->tree = restore;
			break;
		}
		case IN_LOAD_NIL: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_NIL\n" );
			vm_push_tree( 0 );
			break;
		}
		case IN_LOAD_TREE: {
			tree_t *tree;
			read_tree( tree );
			vm_push_tree( tree );
			debug( prg, REALM_BYTECODE, "IN_LOAD_TREE %p id: %d refs: %d\n",
					tree, tree->id, tree->refs );
			break;
		}
		case IN_LOAD_WORD: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_WORD\n" );
			word_t w;
			read_word( w );
			vm_push_type( word_t, w );
			break;
		}
		case IN_LOAD_TRUE: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_TRUE\n" );
			//colm_tree_upref( prg, prg->trueVal );
			vm_push_tree( prg->true_val );
			break;
		}
		case IN_LOAD_FALSE: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_FALSE\n" );
			//colm_tree_upref( prg, prg->falseVal );
			vm_push_tree( prg->false_val );
			break;
		}
		case IN_LOAD_INT: {
			word_t i;
			read_word( i );

			debug( prg, REALM_BYTECODE, "IN_LOAD_INT %d\n", i );

			value_t value = i;
			vm_push_value( value );
			break;
		}
		case IN_LOAD_STR: {
			word_t offset;
			read_word( offset );

			debug( prg, REALM_BYTECODE, "IN_LOAD_STR %d\n", offset );

			head_t *lit = make_literal( prg, offset );
			tree_t *tree = construct_string( prg, lit );
			colm_tree_upref( prg, tree );
			vm_push_tree( tree );
			break;
		}
		case IN_READ_REDUCE: {
			debug_decl( half_t, generic_id );
			half_t reducer_id;
			debug_read_half( generic_id );
			read_half( reducer_id );

			input_t *input = vm_pop_input();

			debug( prg, REALM_BYTECODE, "IN_READ_REDUCE %hd %hd\n", generic_id, reducer_id );

			prg->rtd->read_reduce( prg, reducer_id, input );

			vm_push_tree( 0 );

			break;
		}

		/*
		 * LOAD_GLOBAL
		 */
		case IN_LOAD_GLOBAL_R: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_GLOBAL_R\n" );

			vm_push_struct( prg->global );
			break;
		}
		case IN_LOAD_GLOBAL_WV: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_GLOBAL_WV\n" );

			assert( exec->WV );

			vm_push_struct( prg->global );

			/* Set up the reverse instruction. */
			rcode_unit_start( exec );
			rcode_code( exec, IN_LOAD_GLOBAL_BKT );
			break;
		}
		case IN_LOAD_GLOBAL_WC: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_GLOBAL_WC\n" );

			assert( !exec->WV );

			/* This is identical to the _R version, but using it for writing
			 * would be confusing. */
			vm_push_struct( prg->global );
			break;
		}
		case IN_LOAD_GLOBAL_BKT: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_GLOBAL_BKT\n" );

			vm_push_struct( prg->global );
			break;
		}

		case IN_LOAD_INPUT_R: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_INPUT_R\n" );

			assert( exec->parser != 0 );
			vm_push_input( exec->parser->input );
			break;
		}
		case IN_LOAD_INPUT_WV: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_INPUT_WV\n" );

			assert( exec->WV );

			assert( exec->parser != 0 );
			vm_push_input( exec->parser->input );

			/* Set up the reverse instruction. */
			rcode_unit_start( exec );
			rcode_code( exec, IN_LOAD_INPUT_BKT );
			rcode_word( exec, (word_t)exec->parser->input );
			break;
		}
		case IN_LOAD_INPUT_WC: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_INPUT_WC\n" );

			assert( !exec->WV );

			assert( exec->parser != 0 );
			vm_push_input( exec->parser->input );
			break;
		}
		case IN_LOAD_INPUT_BKT: {
			tree_t *accum_stream;
			read_tree( accum_stream );

			debug( prg, REALM_BYTECODE, "IN_LOAD_INPUT_BKT\n" );

			colm_tree_upref( prg, accum_stream );
			vm_push_tree( accum_stream );
			break;
		}

		case IN_LOAD_CONTEXT_R: {
			short id;
			read_half( id );

			debug( prg, REALM_BYTECODE, "IN_LOAD_CONTEXT_R %hd\n", id );

			vm_push_type( struct_t*, parse_context( prg, exec, id, 0 ) );
			break;
		}
		case IN_LOAD_CONTEXT_WV: {
			short id;
			read_half( id );

			debug( prg, REALM_BYTECODE, "IN_LOAD_CONTEXT_WV %hd\n", id );

			assert( exec->WV );

			vm_push_type( struct_t *, parse_context( prg, exec, id, 1 ) );

			/* Set up the reverse instruction. */
			rcode_unit_start( exec );
			rcode_code( exec, IN_LOAD_CONTEXT_BKT );
			break;
		}
		case IN_LOAD_CONTEXT_WC: {
			short id;
			read_half( id );

			debug( prg, REALM_BYTECODE, "IN_LOAD_CONTEXT_WC %hd\n", id );

			assert( !exec->WV );

			/* This is identical to the _R version, but using it for writing
			 * would be confusing. */
			vm_push_type( struct_t *, parse_context( prg, exec, id, 1 ) );
			break;
		}
		case IN_LOAD_CONTEXT_BKT: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_CONTEXT_BKT\n" );

			vm_push_type( struct_t *, exec->parser->pda_run->context );
			break;
		}

		case IN_SET_PARSER_CONTEXT: {
			debug( prg, REALM_BYTECODE, "IN_SET_PARSER_CONTEXT\n" );

			struct_t *strct = vm_pop_struct();
			parser_t *parser = vm_pop_parser();

			if ( strct == 0 )
				runtime_error( prg, "giving a parser a nil context" );

			colm_parser_set_context( prg, sp, parser, strct );

			vm_push_parser( parser );
			break;
		}

		case IN_SET_PARSER_INPUT: {
			debug( prg, REALM_BYTECODE, "IN_SET_PARSER_INPUT\n" );

			input_t *to_replace_with = vm_pop_input();
			parser_t *parser = vm_pop_parser();

			parser->input = to_replace_with;

			vm_push_parser( parser );

			break;
		}

		case IN_INIT_CAPTURES: {
			consume_byte();

			debug( prg, REALM_BYTECODE, "IN_INIT_CAPTURES\n" );

			/* If there are captures (this is a translate block) then copy them into
			 * the local frame now. */
			struct lang_el_info *lel_info = prg->rtd->lel_info;
			struct pda_run *pda_run = exec->parser->pda_run;
			alph_t **mark = pda_run->mark;

			int i, num_capture_attr = lel_info[pda_run->token_id].num_capture_attr;
			for ( i = 0; i < num_capture_attr; i++ ) {
				struct lang_el_info *lei = &lel_info[exec->parser->pda_run->token_id];
				CaptureAttr *ca = &prg->rtd->capture_attr[lei->capture_attr + i];
				head_t *data = string_alloc_full( prg,
						colm_cstr_from_alph( mark[ca->mark_enter] ),
						mark[ca->mark_leave] - mark[ca->mark_enter] );
				tree_t *string = construct_string( prg, data );
				colm_tree_upref( prg, string );
				set_local( exec, -1 - i, string );
			}
			break;
		}
		case IN_INIT_RHS_EL: {
			half_t position;
			short field;
			read_half( position );
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_INIT_RHS_EL %hd\n", field );

			tree_t *val = get_rhs_el( prg, exec->parser->pda_run->red_lel->shadow->tree, position );
			colm_tree_upref( prg, val );
			vm_set_local(exec, field, val);
			break;
		}

		case IN_INIT_LHS_EL: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_INIT_LHS_EL %hd\n", field );

			/* We transfer it to to the local field. Possibly take a copy. */
			tree_t *val = exec->parser->pda_run->red_lel->shadow->tree;

			/* Save it. */
			colm_tree_upref( prg, val );
			exec->parser->pda_run->parsed = val;

			exec->parser->pda_run->red_lel->shadow->tree = 0;
			vm_set_local(exec, field, val);
			break;
		}
		case IN_STORE_LHS_EL: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_STORE_LHS_EL %hd\n", field );

			tree_t *val = vm_get_local(exec, field);
			vm_set_local(exec, field, 0);
			exec->parser->pda_run->red_lel->shadow->tree = val;
			break;
		}
		case IN_UITER_ADVANCE: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_UITER_ADVANCE\n" );

			/* Get the iterator. */
			user_iter_t *uiter = (user_iter_t*) vm_get_local(exec, field);

			assert( uiter->yield_size == (vm_ssize() - uiter->root_size) );

			/* Fix the return instruction pointer: the unwind code after
			 * this instruction, which an exit in the iterator runs. */
			uiter->stack_root[-IFR_AA + IFR_RIN] = (SW)instr;

			instr = uiter->resume;
			exec->frame_ptr = uiter->frame;
			exec->iframe_ptr = &uiter->stack_root[-IFR_AA];

			/* Resuming a function the iterator called: take back its frame
			 * id, which IN_YIELD kept on the stack. */
			if ( exec->frame_ptr != exec->iframe_ptr )
				exec->frame_id = vm_pop_type( long );

			/* The iterator goes on after the unwind code of its yield. */
			instr = skip_unwind( instr );
			break;
		}
		case IN_UITER_GET_CUR_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_UITER_GET_CUR_R\n" );

			user_iter_t *uiter = (user_iter_t*) vm_get_local(exec, field);
			tree_t *val = uiter->ref.kid->tree;
			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_UITER_GET_CUR_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_UITER_GET_CUR_WC\n" );

			user_iter_t *uiter = (user_iter_t*) vm_get_local(exec, field);
			split_ref( prg, &sp, &uiter->ref );
			tree_t *split = uiter->ref.kid->tree;
			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_UITER_SET_CUR_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_UITER_SET_CUR_WC\n" );

			tree_t *t = vm_pop_tree();
			user_iter_t *uiter = (user_iter_t*) vm_get_local(exec, field);
			if ( t == 0 && ref_names_child( prg, &uiter->ref ) )
				runtime_error( prg, "setting a child to nil" );
			split_ref( prg, &sp, &uiter->ref );
			tree_t *old = uiter->ref.kid->tree;
			set_uiter_cur( prg, uiter, t );
			colm_tree_downref( prg, sp, old );
			break;
		}
		case IN_GET_LOCAL_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_LOCAL_R %hd\n", field );

			tree_t *val = vm_get_local(exec, field);
			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_GET_LOCAL_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_LOCAL_WC %hd\n", field );

			tree_t *split = get_local_split( prg, exec, field );
			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_SET_LOCAL_WC: {
			short field;
			read_half( field );
			debug( prg, REALM_BYTECODE, "IN_SET_LOCAL_WC %hd\n", field );

			tree_t *val = vm_pop_tree();
			colm_tree_downref( prg, sp, vm_get_local(exec, field) );
			set_local( exec, field, val );
			break;
		}
		case IN_GET_LOCAL_VAL_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_LOCAL_VAL_R %hd\n", field );

			tree_t *val = vm_get_local(exec, field);
			vm_push_tree( val );
			break;
		}
		case IN_SET_LOCAL_VAL_WC: {
			short field;
			read_half( field );
			debug( prg, REALM_BYTECODE, "IN_SET_LOCAL_VAL_WC %hd\n", field );

			tree_t *val = vm_pop_tree();
			vm_set_local(exec, field, val);
			break;
		}
		case IN_SAVE_RET: {
			debug( prg, REALM_BYTECODE, "IN_SAVE_RET\n" );

			value_t val = vm_pop_value();
			vm_set_local(exec, FR_RV, (tree_t*)val);
			break;
		}
		case IN_GET_LOCAL_REF_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_LOCAL_REF_R\n" );

			/* A ref to a child that the tree's production doesn't have has
			 * no kid. It reads as nil, as the child does. */
			ref_t *ref = (ref_t*) vm_get_plocal(exec, field);
			tree_t *val = ref->kid != 0 ? ref->kid->tree : 0;
			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_GET_LOCAL_REF_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_LOCAL_REF_WC\n" );

			/* With no kid, the ref reads as nil and has nothing to split. A
			 * write inside it stops as one inside a nil tree does. */
			ref_t *ref = (ref_t*) vm_get_plocal(exec, field);
			tree_t *val = 0;
			if ( ref->kid != 0 ) {
				split_ref( prg, &sp, ref );
				val = ref->kid->tree;
			}
			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_SET_LOCAL_REF_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_SET_LOCAL_REF_WC\n" );

			tree_t *val = vm_pop_tree();
			ref_t *ref = (ref_t*) vm_get_plocal(exec, field);
			if ( ref->kid == 0 )
				runtime_error( prg, "setting a child the tree's production doesn't have" );
			if ( val == 0 && ref_names_child( prg, ref ) )
				runtime_error( prg, "setting a child to nil" );
			split_ref( prg, &sp, ref );
			ref_set_value( prg, sp, ref, val );
			break;
		}
		case IN_GET_FIELD_TREE_R: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_GET_FIELD_TREE_R %d\n", field );

			tree_t *obj = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "reading an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "reading an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			tree_t *val = colm_tree_get_field( obj, field );
			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_GET_FIELD_TREE_WC: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_GET_FIELD_TREE_WC %d\n", field );

			tree_t *obj = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "reading an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "reading an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			tree_t *split = get_field_split( prg, obj, field );
			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_GET_FIELD_TREE_WV: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_GET_FIELD_TREE_WV\n" );

			tree_t *obj = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "reading an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "reading an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			tree_t *split = get_field_split( prg, obj, field );
			colm_tree_upref( prg, split );
			vm_push_tree( split );

			/* Set up the reverse instruction. */
			rcode_code( exec, IN_GET_FIELD_TREE_BKT );
			rcode_half( exec, field );
			break;
		}
		case IN_GET_FIELD_TREE_BKT: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_FIELD_TREE_BKT\n" );

			tree_t *obj = vm_pop_tree();
			colm_tree_downref( prg, sp, obj );

			tree_t *split = get_field_split( prg, obj, field );
			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_SET_FIELD_TREE_WC: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_SET_FIELD_TREE_WC %d\n", field );

			tree_t *obj = vm_pop_tree();
			tree_t *val = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "setting an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "setting an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			/* Downref the old value. */
			tree_t *prev = colm_tree_get_field( obj, field );
			colm_tree_downref( prg, sp, prev );

			colm_tree_set_field( prg, obj, field, val );
			break;
		}
		case IN_SET_FIELD_TREE_WV: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_SET_FIELD_TREE_WV %d\n", field );

			tree_t *obj = vm_pop_tree();
			tree_t *val = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "setting an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "setting an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			/* Save the old value, then set the field. */
			tree_t *prev = colm_tree_get_field( obj, field );
			colm_tree_set_field( prg, obj, field, val );

			/* Set up the reverse instruction. */
			rcode_code( exec, IN_SET_FIELD_TREE_BKT );
			rcode_half( exec, field );
			rcode_word( exec, (word_t)prev );
			rcode_unit_term( exec );
			break;
		}
		case IN_SET_FIELD_TREE_BKT: {
			short field;
			tree_t *val;
			read_half( field );
			read_tree( val );

			debug( prg, REALM_BYTECODE, "IN_SET_FIELD_TREE_BKT\n" );

			tree_t *obj = vm_pop_tree();
			colm_tree_downref( prg, sp, obj );

			/* Downref the old value. */
			tree_t *prev = colm_tree_get_field( obj, field );
			colm_tree_downref( prg, sp, prev );

			colm_tree_set_field( prg, obj, field, val );
			break;
		}
		case IN_SET_FIELD_TREE_LEAVE_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_SET_FIELD_TREE_LEAVE_WC\n" );

			/* Note that we don't downref the object here because we are
			 * leaving it on the stack. */
			tree_t *obj = vm_pop_tree();
			tree_t *val = vm_pop_tree();

			/* Downref the old value. */
			tree_t *prev = colm_tree_get_field( obj, field );
			colm_tree_downref( prg, sp, prev );

			/* Set the field. */
			colm_tree_set_field( prg, obj, field, val );

			/* Leave the object on the top of the stack. */
			vm_push_tree( obj );
			break;
		}
		case IN_GET_FIELD_VAL_R: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_GET_FIELD_VAL_R %d\n", field );

			tree_t *obj = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "reading an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "reading an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			tree_t *pointer = colm_tree_get_field( obj, field );
			value_t value = 0;
			if ( pointer != 0 )
				value = colm_get_pointer_val( pointer );
			vm_push_value( value );
			break;
		}
		case IN_SET_FIELD_VAL_WC: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_SET_FIELD_VAL_WC %d\n", field );

			tree_t *obj = vm_pop_tree();
			value_t value = vm_pop_value();
			if ( obj == 0 )
				runtime_error( prg, "setting an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "setting an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			/* Downref the old value. */
			tree_t *prev = colm_tree_get_field( obj, field );
			colm_tree_downref( prg, sp, prev );

			/* Make it into a pointer. */
			tree_t *pointer = colm_construct_pointer( prg, value );
			colm_tree_upref( prg, pointer );

			colm_tree_set_field( prg, obj, field, pointer );
			break;
		}
		case IN_SET_FIELD_VAL_WV: {
			short field;
			half_t obj_id;
			read_half( field );
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_SET_FIELD_VAL_WV %d\n", field );

			tree_t *obj = vm_pop_tree();
			value_t value = vm_pop_value();
			if ( obj == 0 )
				runtime_error( prg, "setting an attribute of a nil tree" );
			check_attr_type( prg, obj, obj_id, "setting an attribute of a tree of another type" );
			colm_tree_downref( prg, sp, obj );

			/* Make it into a pointer, as IN_SET_FIELD_VAL_WC does. Save the
			 * old pointer, then set the field. */
			tree_t *pointer = colm_construct_pointer( prg, value );
			colm_tree_upref( prg, pointer );

			tree_t *prev = colm_tree_get_field( obj, field );
			colm_tree_set_field( prg, obj, field, pointer );

			/* The old value is a pointer tree too, so the reverse is the one
			 * a tree attribute's set has. */
			rcode_code( exec, IN_SET_FIELD_TREE_BKT );
			rcode_half( exec, field );
			rcode_word( exec, (word_t)prev );
			rcode_unit_term( exec );
			break;
		}
		case IN_VAL_TO_POINTER: {
			debug( prg, REALM_BYTECODE, "IN_VAL_TO_POINTER\n" );

			/* Wrap the value as IN_SET_FIELD_VAL_WC does, for an attribute
			 * that is set by taking a tree. */
			value_t value = vm_pop_value();
			tree_t *pointer = colm_construct_pointer( prg, value );
			colm_tree_upref( prg, pointer );
			vm_push_tree( pointer );
			break;
		}
		case IN_NEW_STRUCT: {
			short id;
			read_half( id );

			debug( prg, REALM_BYTECODE, "IN_NEW_STRUCT %hd\n", id );
			struct_t *item = colm_struct_new( prg, id );
			vm_push_struct( item );
			break;
		}
		case IN_NEW_STREAM: {
			debug( prg, REALM_BYTECODE, "IN_NEW_STREAM\n" );
			stream_t *item = colm_stream_open_collect( prg );
			vm_push_stream( item );
			break;
		}
		case IN_GET_COLLECT_STRING: {
			debug( prg, REALM_BYTECODE, "IN_GET_COLLECT_STRING\n" );
			stream_t *stream = vm_pop_stream();
			if ( stream == 0 )
				runtime_error( prg, "reading the tree of a nil stream" );
			str_t *str = collect_string( prg, stream );
			colm_tree_upref( prg, (tree_t*)str );
			vm_push_string( str );
			break;
		}
		case IN_GET_STRUCT_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_STRUCT_R %d\n", field );

			tree_t *obj = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "reading a field of a nil struct" );
			tree_t *val = colm_struct_get_field( obj, tree_t*, field );
			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_GET_STRUCT_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_STRUCT_WC %d\n", field );

			struct_t *obj = vm_pop_struct();
			if ( obj == 0 )
				runtime_error( prg, "reading a field of a nil struct" );
			tree_t *split = get_struct_split( prg, obj, field );
			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_GET_STRUCT_WV: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_STRUCT_WV\n" );

			struct_t *obj = vm_pop_struct();
			if ( obj == 0 )
				runtime_error( prg, "reading a field of a nil struct" );
			tree_t *split = get_struct_split( prg, obj, field );
			colm_tree_upref( prg, split );
			vm_push_tree( split );

			/* Set up the reverse instruction. */
			rcode_code( exec, IN_GET_STRUCT_BKT );
			rcode_half( exec, field );
			break;
		}
		case IN_GET_STRUCT_BKT: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_STRUCT_BKT %hd\n", field );

			/* The object is a struct, as in IN_GET_STRUCT_WV. The tree is
			 * split again, as IN_GET_FIELD_TREE_BKT splits an attribute. */
			struct_t *obj = vm_pop_struct();
			tree_t *split = get_struct_split( prg, obj, field );
			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_SET_STRUCT_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_WC %d\n", field );

			tree_t *obj = vm_pop_tree();
			tree_t *val = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "setting a field of a nil struct" );

			/* Downref the old value. */
			tree_t *prev = colm_struct_get_field( obj, tree_t*, field );
			colm_tree_downref( prg, sp, prev );
			colm_struct_set_field( obj, tree_t*, field, val );
			break;
		}
		case IN_SET_STRUCT_WV: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_WV %d\n", field );

			struct_t *obj = vm_pop_struct();
			tree_t *val = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "setting a field of a nil struct" );

			/* Save the old value, then set the field. */
			tree_t *prev = colm_struct_get_field( obj, tree_t*, field );
			colm_struct_set_field( obj, tree_t*, field, val );

			/* Set up the reverse instruction. */
			rcode_code( exec, IN_SET_STRUCT_BKT );
			rcode_half( exec, field );
			rcode_word( exec, (word_t)prev );
			rcode_unit_term( exec );
			break;
		}
		case IN_SET_STRUCT_BKT: {
			short field;
			tree_t *val;
			read_half( field );
			read_tree( val );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_BKT\n" );

			tree_t *obj = vm_pop_tree();

			/* Downref the old value. */
			tree_t *prev = colm_struct_get_field( obj, tree_t*, field );
			colm_tree_downref( prg, sp, prev );

			colm_struct_set_field( obj, tree_t*, field, val );
			break;
		}
		case IN_GET_STRUCT_VAL_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_STRUCT_VAL_R %d\n", field );

			tree_t *obj = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "reading a field of a nil struct" );
			tree_t *val = colm_struct_get_field( obj, tree_t*, field );
			vm_push_tree( val );
			break;
		}
		case IN_SET_STRUCT_VAL_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_VAL_WC %d\n", field );

			struct_t *strct = vm_pop_struct();
			tree_t *val = vm_pop_tree();
			if ( strct == 0 )
				runtime_error( prg, "setting a field of a nil struct" );

			colm_struct_set_field( strct, tree_t*, field, val );
			break;
		}
		case IN_SET_STRUCT_VAL_WV: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_VAL_WV %d\n", field );

			struct_t *strct = vm_pop_struct();
			tree_t *val = vm_pop_tree();
			if ( strct == 0 )
				runtime_error( prg, "setting a field of a nil struct" );

			tree_t *prev = colm_struct_get_field( strct, tree_t*, field );
			colm_struct_set_field( strct, tree_t*, field, val );

			rcode_code( exec, IN_SET_STRUCT_VAL_BKT );
			rcode_half( exec, field );
			rcode_word( exec, (word_t)prev );
			rcode_unit_term( exec );
			break;
		}
		case IN_SET_STRUCT_VAL_BKT: {
			short field;
			tree_t *val;
			read_half( field );
			read_tree( val );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_VAL_BKT\n" );

			tree_t *obj = vm_pop_tree();

			colm_struct_set_field( obj, tree_t*, field, val );
			break;
		}
		case IN_GET_RHS_VAL_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_RHS_VAL_R\n" );

			tree_t *obj = vm_pop_tree(), *val = 0;
			if ( obj == 0 )
				runtime_error( prg, "reading a child of a nil tree" );
			colm_tree_downref( prg, sp, obj );

			long pos = rhs_val_pos( obj, &instr );
			if ( pos >= 0 )
				val = get_rhs_el( prg, obj, pos );

			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_GET_RHS_VAL_WC: {
			debug( prg, REALM_BYTECODE, "IN_GET_RHS_VAL_WC\n" );

			tree_t *obj = vm_pop_tree(), *split = 0;
			if ( obj == 0 )
				runtime_error( prg, "reading a child of a nil tree" );
			colm_tree_downref( prg, sp, obj );

			/* A child the production doesn't have is nil, and the write that
			 * follows stops on it. */
			long pos = rhs_val_pos( obj, &instr );
			if ( pos >= 0 )
				split = get_rhs_el_split( prg, obj, pos );

			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_GET_RHS_VAL_WV: {
			debug( prg, REALM_BYTECODE, "IN_GET_RHS_VAL_WV\n" );

			tree_t *obj = vm_pop_tree(), *split = 0;
			if ( obj == 0 )
				runtime_error( prg, "reading a child of a nil tree" );
			colm_tree_downref( prg, sp, obj );

			long pos = rhs_val_pos( obj, &instr );
			if ( pos >= 0 ) {
				split = get_rhs_el_split( prg, obj, pos );

				/* Set up the reverse instruction. */
				rcode_code( exec, IN_GET_RHS_VAL_BKT );
				rcode_half( exec, pos );
			}

			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_GET_RHS_VAL_BKT: {
			short pos;
			read_half( pos );

			debug( prg, REALM_BYTECODE, "IN_GET_RHS_VAL_BKT %hd\n", pos );

			tree_t *obj = vm_pop_tree();
			colm_tree_downref( prg, sp, obj );

			tree_t *split = get_rhs_el_split( prg, obj, pos );
			colm_tree_upref( prg, split );
			vm_push_tree( split );
			break;
		}
		case IN_SET_RHS_VAL_WC: {
			debug( prg, REALM_BYTECODE, "IN_SET_RHS_VAL_WC\n" );

			tree_t *obj = vm_pop_tree();
			tree_t *val = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "setting a child of a nil tree" );
			/* A child can't be nil. An attribute can: IN_SET_FIELD_TREE_WC sets it. */
			if ( val == 0 )
				runtime_error( prg, "setting a child to nil" );
			colm_tree_downref( prg, sp, obj );

			long pos = rhs_val_pos( obj, &instr );
			if ( pos < 0 )
				runtime_error( prg, "setting a child the tree's production doesn't have" );

			tree_t *prev = get_rhs_el( prg, obj, pos );
			colm_tree_downref( prg, sp, prev );
			set_rhs_el( prg, obj, pos, val );
			break;
		}
		case IN_SET_RHS_VAL_WV: {
			debug( prg, REALM_BYTECODE, "IN_SET_RHS_VAL_WV\n" );

			tree_t *obj = vm_pop_tree();
			tree_t *val = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "setting a child of a nil tree" );
			if ( val == 0 )
				runtime_error( prg, "setting a child to nil" );
			colm_tree_downref( prg, sp, obj );

			long pos = rhs_val_pos( obj, &instr );
			if ( pos < 0 )
				runtime_error( prg, "setting a child the tree's production doesn't have" );

			/* Save the old value, then set the child. */
			tree_t *prev = get_rhs_el( prg, obj, pos );
			set_rhs_el( prg, obj, pos, val );

			/* Set up the reverse instruction. */
			rcode_code( exec, IN_SET_RHS_VAL_BKT );
			rcode_half( exec, pos );
			rcode_word( exec, (word_t)prev );
			rcode_unit_term( exec );
			break;
		}
		case IN_SET_RHS_VAL_BKT: {
			short pos;
			tree_t *val;
			read_half( pos );
			read_tree( val );

			debug( prg, REALM_BYTECODE, "IN_SET_RHS_VAL_BKT %hd\n", pos );

			tree_t *obj = vm_pop_tree();
			colm_tree_downref( prg, sp, obj );

			/* Downref the value the write set, and put the old one back. */
			tree_t *prev = get_rhs_el( prg, obj, pos );
			colm_tree_downref( prg, sp, prev );
			set_rhs_el( prg, obj, pos, val );
			break;
		}
		case IN_POP_TREE: {
			debug( prg, REALM_BYTECODE, "IN_POP_TREE\n" );

			tree_t *val = vm_pop_tree();
			colm_tree_downref( prg, sp, val );
			break;
		}
		case IN_POP_VAL: {
			debug( prg, REALM_BYTECODE, "IN_POP_VAL\n" );

			vm_pop_tree();
			break;
		}
		case IN_EXPR_WORDS: {
			half_t count, loop;
			short field;
			read_half( count );
			read_half( loop );
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_EXPR_WORDS %lu %lu %hd\n",
					count, loop, field );

			/* At the start of the unwind code of a call, a parse or an exit:
			 * how many words it pops, and where they lie. */
			if ( checking_words() )
				check_expr_words( prg, exec, sp, count, loop, field );
			break;
		}
		case IN_POP_N_WORDS: {
			short n;
			read_half( n );

			debug( prg, REALM_BYTECODE, "IN_POP_N_WORDS %hd\n", n );

			vm_popn( n );
			break;
		}
		case IN_INT_TO_STR: {
			debug( prg, REALM_BYTECODE, "IN_INT_TO_STR\n" );

			value_t i = vm_pop_value();
			head_t *res = int_to_str( prg, (long)i );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			break;
		}
		case IN_TREE_TO_STR_XML: {
			debug( prg, REALM_BYTECODE, "IN_TREE_TO_STR_XML_AC\n" );

			tree_t *tree = vm_pop_tree();
			head_t *res = tree_to_str_xml( prg, sp, tree, false, false );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_TREE_TO_STR_XML_AC: {
			debug( prg, REALM_BYTECODE, "IN_TREE_TO_STR_XML_AC\n" );

			tree_t *tree = vm_pop_tree();
			head_t *res = tree_to_str_xml_ac( prg, sp, tree, false, false );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_TREE_TO_STR_POSTFIX: {
			debug( prg, REALM_BYTECODE, "IN_TREE_TO_STR_XML_AC\n" );

			tree_t *tree = vm_pop_tree();
			head_t *res = tree_to_str_postfix( prg, sp, tree, false, false );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_TREE_TO_STR: {
			debug( prg, REALM_BYTECODE, "IN_TREE_TO_STR\n" );

			tree_t *tree = vm_pop_tree();
			head_t *res = tree_to_str( prg, sp, tree, false, false );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_TREE_TO_STR_TRIM: {
			debug( prg, REALM_BYTECODE, "IN_TREE_TO_STR_TRIM\n" );

			tree_t *tree = vm_pop_tree();
			head_t *res = tree_to_str( prg, sp, tree, true, false );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_TREE_TO_STR_TRIM_A: {
			debug( prg, REALM_BYTECODE, "IN_TREE_TO_STR_TRIM_A\n" );

			tree_t *tree = vm_pop_tree();
			head_t *res = tree_to_str( prg, sp, tree, true, true );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_TREE_TRIM: {
			debug( prg, REALM_BYTECODE, "IN_TREE_TRIM\n" );

			tree_t *tree = vm_pop_tree();
			tree_t *trimmed = tree_trim( prg, sp, tree );
			vm_push_tree( trimmed );
			break;
		}
		case IN_CONCAT_STR: {
			debug( prg, REALM_BYTECODE, "IN_CONCAT_STR\n" );

			str_t *s2 = vm_pop_string();
			str_t *s1 = vm_pop_string();
			if ( s1 == 0 || s2 == 0 )
				runtime_error( prg, "joining a nil str" );
			head_t *res = concat_str( s1->value, s2->value );
			tree_t *str = construct_string( prg, res );
			colm_tree_upref( prg, str );
			colm_tree_downref( prg, sp, (tree_t*)s1 );
			colm_tree_downref( prg, sp, (tree_t*)s2 );
			vm_push_tree( str );
			break;
		}

		case IN_STR_LENGTH: {
			debug( prg, REALM_BYTECODE, "IN_STR_LENGTH\n" );

			str_t *str = vm_pop_string();
			if ( str == 0 )
				runtime_error( prg, "reading the length of a nil str" );
			long len = string_length( str->value );
			value_t res = len;
			vm_push_value( res );
			colm_tree_downref( prg, sp, (tree_t*)str );
			break;
		}
		case IN_JMP_FALSE_TREE: {
			short dist;
			read_half( dist );

			debug( prg, REALM_BYTECODE, "IN_JMP_FALSE_TREE %d\n", dist );

			tree_t *tree = vm_pop_tree();
			if ( test_false( prg, tree ) )
				instr += dist;
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_JMP_TRUE_TREE: {
			short dist;
			read_half( dist );

			debug( prg, REALM_BYTECODE, "IN_JMP_TRUE_TREE %d\n", dist );

			tree_t *tree = vm_pop_tree();
			if ( !test_false( prg, tree ) )
				instr += dist;
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_JMP_FALSE_VAL: {
			short dist;
			read_half( dist );

			debug( prg, REALM_BYTECODE, "IN_JMP_FALSE_VAL %d\n", dist );

			tree_t *tree = vm_pop_tree();
			if ( tree == 0 )
				instr += dist;
			break;
		}
		case IN_JMP_TRUE_VAL: {
			short dist;
			read_half( dist );

			debug( prg, REALM_BYTECODE, "IN_JMP_TRUE_VAL %d\n", dist );

			tree_t *tree = vm_pop_tree();
			if ( tree != 0 )
				instr += dist;
			break;
		}
		case IN_JMP: {
			short dist;
			read_half( dist );

			debug( prg, REALM_BYTECODE, "IN_JMP\n" );

			instr += dist;
			break;
		}
		case IN_REJECT: {
			debug( prg, REALM_BYTECODE, "IN_REJECT\n" );

			/* Only a production's action can reject. A function can be
			 * called from one, so the compiler can't always tell. */
			if ( exec->parser == 0 || !exec->parser->pda_run->in_reduction_action )
				runtime_error( prg, "reject outside a production action" );

			exec->parser->pda_run->reject = true;
			break;
		}

		/*
		 * Binary comparison operators.
		 */
		case IN_TST_EQL_TREE: {
			debug( prg, REALM_BYTECODE, "IN_TST_EQL_TREE\n" );

			tree_t *o2 = vm_pop_tree();
			tree_t *o1 = vm_pop_tree();
			long r = colm_cmp_tree( prg, o1, o2 );
			value_t val = r == 0 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			colm_tree_downref( prg, sp, o1 );
			colm_tree_downref( prg, sp, o2 );
			break;
		}
		case IN_TST_EQL_VAL: {
			debug( prg, REALM_BYTECODE, "IN_TST_EQL_VAL\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			value_t val = o1 == o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}
		case IN_TST_NOT_EQL_TREE: {
			debug( prg, REALM_BYTECODE, "IN_TST_NOT_EQL_TREE\n" );

			tree_t *o2 = vm_pop_tree();
			tree_t *o1 = vm_pop_tree();
			long r = colm_cmp_tree( prg, o1, o2 );
			value_t val = r != 0 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			colm_tree_downref( prg, sp, o1 );
			colm_tree_downref( prg, sp, o2 );
			break;
		}
		case IN_TST_NOT_EQL_VAL: {
			debug( prg, REALM_BYTECODE, "IN_TST_NOT_EQL_VAL\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			value_t val = o1 != o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}
		case IN_TST_LESS_VAL: {
			debug( prg, REALM_BYTECODE, "IN_TST_LESS_VAL\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			value_t res = (long)o1 < (long)o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( res );
			break;
		}
		case IN_TST_LESS_TREE: {
			debug( prg, REALM_BYTECODE, "IN_TST_LESS_TREE\n" );

			tree_t *o2 = vm_pop_tree();
			tree_t *o1 = vm_pop_tree();
			long r = colm_cmp_tree( prg, o1, o2 );
			value_t val = r < 0 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			colm_tree_downref( prg, sp, o1 );
			colm_tree_downref( prg, sp, o2 );
			break;
		}
		case IN_TST_LESS_EQL_VAL: {
			debug( prg, REALM_BYTECODE, "IN_TST_LESS_EQL_VAL\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			value_t val = (long)o1 <= (long)o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}
		case IN_TST_LESS_EQL_TREE: {
			debug( prg, REALM_BYTECODE, "IN_TST_LESS_EQL_TREE\n" );

			tree_t *o2 = vm_pop_tree();
			tree_t *o1 = vm_pop_tree();
			long r = colm_cmp_tree( prg, o1, o2 );
			value_t val = r <= 0 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			colm_tree_downref( prg, sp, o1 );
			colm_tree_downref( prg, sp, o2 );
			break;
		}
		case IN_TST_GRTR_VAL: {
			debug( prg, REALM_BYTECODE, "IN_TST_GRTR_VAL\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			value_t val = (long)o1 > (long)o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}
		case IN_TST_GRTR_TREE: {
			debug( prg, REALM_BYTECODE, "IN_TST_GRTR_TREE\n" );

			tree_t *o2 = vm_pop_tree();
			tree_t *o1 = vm_pop_tree();
			long r = colm_cmp_tree( prg, o1, o2 );
			value_t val = r > 0 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			colm_tree_downref( prg, sp, o1 );
			colm_tree_downref( prg, sp, o2 );
			break;
		}
		case IN_TST_GRTR_EQL_VAL: {
			debug( prg, REALM_BYTECODE, "IN_TST_GRTR_EQL_VAL\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();

			value_t val = (long)o1 >= (long)o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}
		case IN_TST_GRTR_EQL_TREE: {
			debug( prg, REALM_BYTECODE, "IN_TST_GRTR_EQL_TREE\n" );

			tree_t *o2 = vm_pop_tree();
			tree_t *o1 = vm_pop_tree();
			long r = colm_cmp_tree( prg, o1, o2 );
			value_t val = r >= 0 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			colm_tree_downref( prg, sp, o1 );
			colm_tree_downref( prg, sp, o2 );
			break;
		}
		case IN_TST_LOGICAL_AND: {
			debug( prg, REALM_BYTECODE, "IN_TST_LOGICAL_AND\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			value_t val = o1 && o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}
		case IN_TST_LOGICAL_OR: {
			debug( prg, REALM_BYTECODE, "IN_TST_LOGICAL_OR\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			value_t val = o1 || o2 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}

		case IN_TST_NZ_TREE: {
			debug( prg, REALM_BYTECODE, "IN_TST_NZ_TREE\n" );

			tree_t *tree = vm_pop_tree();
			long r = !test_false( prg, tree );
			colm_tree_downref( prg, sp, tree );
			vm_push_value( r );
			break;
		}
		
		case IN_NOT_VAL: {
			debug( prg, REALM_BYTECODE, "IN_NOT_VAL\n" );

			value_t o1 = vm_pop_value();
			value_t val = o1 == 0 ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			break;
		}

		case IN_NOT_TREE: {
			debug( prg, REALM_BYTECODE, "IN_NOT_TREE\n" );

			tree_t *tree = vm_pop_tree();
			long r = test_false( prg, tree );
			value_t val = r ? TRUE_VAL : FALSE_VAL;
			vm_push_value( val );
			colm_tree_downref( prg, sp, tree );
			break;
		}

		case IN_ADD_INT: {
			debug( prg, REALM_BYTECODE, "IN_ADD_INT\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			long r = (long)o1 + (long)o2;
			value_t val = r;
			vm_push_value( val );
			break;
		}
		case IN_MULT_INT: {
			debug( prg, REALM_BYTECODE, "IN_MULT_INT\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			long r = (long)o1 * (long)o2;
			value_t val = r;
			vm_push_value( val );
			break;
		}
		case IN_DIV_INT: {
			debug( prg, REALM_BYTECODE, "IN_DIV_INT\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			long r = (long)o1 / (long)o2;
			value_t val = r;
			vm_push_value( val );
			break;
		}
		case IN_SUB_INT: {
			debug( prg, REALM_BYTECODE, "IN_SUB_INT\n" );

			value_t o2 = vm_pop_value();
			value_t o1 = vm_pop_value();
			long r = (long)o1 - (long)o2;
			value_t val = r;
			vm_push_value( val );
			break;
		}
		case IN_DUP_VAL: {
			debug( prg, REALM_BYTECODE, "IN_DUP_VAL\n" );

			word_t val = (word_t)vm_top();
			vm_push_type( word_t, val );
			break;
		}
		case IN_DUP_TREE: {
			debug( prg, REALM_BYTECODE, "IN_DUP_TREE\n" );

			tree_t *val = vm_top();
			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}
		case IN_TRITER_FROM_REF: {
			short field;
			half_t arg_size;
			half_t search_type_id;
			read_half( field );
			read_half( arg_size );
			read_half( search_type_id );

			debug( prg, REALM_BYTECODE, "IN_TRITER_FROM_REF "
					"%hd %hd %hd\n", field, arg_size, search_type_id );

			ref_t root_ref;
			root_ref.kid = vm_pop_kid();
			root_ref.next = vm_pop_ref();

			/* A labelled child the production doesn't have gives no kid. */
			if ( root_ref.kid == 0 || root_ref.kid->tree == 0 )
				runtime_error( prg, "for loop over a nil tree" );

			void *mem = vm_get_plocal(exec, field);

			tree_t **stack_root = vm_ptop();
			long root_size = vm_ssize();

			colm_init_tree_iter( (tree_iter_t*)mem, stack_root,
					arg_size, root_size, &root_ref, search_type_id );
			break;
		}
		case IN_TRITER_UNWIND:
		case IN_TRITER_DESTROY: {
			short field;
			read_half( field );

			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			debug( prg, REALM_BYTECODE, "IN_TRITER_DESTROY %hd %d\n",
					field, iter->yield_size );
			colm_tree_iter_destroy( prg, &sp, iter );
			break;
		}
		case IN_REV_TRITER_FROM_REF: {
			short field;
			half_t arg_size;
			half_t search_type_id;
			read_half( field );
			read_half( arg_size );
			read_half( search_type_id );

			debug( prg, REALM_BYTECODE, "IN_REV_TRITER_FROM_REF "
					"%hd %hd %hd\n", field, arg_size, search_type_id );

			ref_t root_ref;
			root_ref.kid = vm_pop_kid();
			root_ref.next = vm_pop_ref();

			/* A labelled child the production doesn't have gives no kid. */
			if ( root_ref.kid == 0 || root_ref.kid->tree == 0 )
				runtime_error( prg, "for loop over a nil tree" );

			tree_t **stack_root = vm_ptop();
			long root_size = vm_ssize();
			
			int children = 0;
			kid_t *kid = tree_child( prg, root_ref.kid->tree );
			while ( kid != 0 ) {
				vm_push_kid( kid );
				kid = kid->next;
				children++;
			}

			void *mem = vm_get_plocal(exec, field);
			colm_init_rev_tree_iter( (rev_tree_iter_t*)mem, stack_root,
					arg_size, root_size, &root_ref, search_type_id, children );
			break;
		}
		case IN_REV_TRITER_UNWIND:
		case IN_REV_TRITER_DESTROY: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_REV_TRITER_DESTROY\n" );

			rev_tree_iter_t *iter = (rev_tree_iter_t*) vm_get_plocal(exec, field);
			colm_rev_tree_iter_destroy( prg, &sp, iter );
			break;
		}
		case IN_TREE_SEARCH: {
			word_t id;
			read_word( id );

			debug( prg, REALM_BYTECODE, "IN_TREE_SEARCH\n" );

			tree_t *tree = vm_pop_tree();
			tree_t *res = tree_search( prg, tree, id );
			colm_tree_upref( prg, res );
			vm_push_tree( res );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_TRITER_ADVANCE: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_ADVANCE\n" );

			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = tree_iter_advance( prg, &sp, iter, false );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_TRITER_WIG_ADVANCE: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_WIG_ADVANCE\n" );

			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = tree_iter_advance( prg, &sp, iter, true );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_TRITER_NEXT_CHILD: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_NEXT_CHILD\n" );

			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = tree_iter_next_child( prg, &sp, iter );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_REV_TRITER_PREV_CHILD: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_REV_TRITER_PREV_CHILD\n" );

			rev_tree_iter_t *iter = (rev_tree_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = tree_rev_iter_prev_child( prg, &sp, iter );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_TRITER_NEXT_REPEAT: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_NEXT_REPEAT\n" );

			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = tree_iter_next_repeat( prg, &sp, iter );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_TRITER_PREV_REPEAT: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_PREV_REPEAT\n" );

			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = tree_iter_prev_repeat( prg, &sp, iter );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_TRITER_GET_CUR_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_GET_CUR_R\n" );
			
			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			tree_t *tree = tree_iter_deref_cur( iter );
			colm_tree_upref( prg, tree );
			vm_push_tree( tree );
			break;
		}
		case IN_TRITER_GET_CUR_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_GET_CUR_WC\n" );
			
			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			split_iter_cur( prg, &sp, iter );
			tree_t *tree = tree_iter_deref_cur( iter );
			colm_tree_upref( prg, tree );
			vm_push_tree( tree );
			break;
		}
		case IN_TRITER_SET_CUR_WC: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_SET_CUR_WC\n" );

			tree_t *tree = vm_pop_tree();
			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			if ( tree == 0 && ref_names_child( prg, &iter->ref ) )
				runtime_error( prg, "setting a child to nil" );
			split_iter_cur( prg, &sp, iter );
			tree_t *old = tree_iter_deref_cur( iter );
			set_triter_cur( prg, iter, tree );
			colm_tree_downref( prg, sp, old );
			break;
		}
		case IN_GEN_ITER_FROM_REF: {
			short field;
			half_t arg_size;
			half_t generic_id;
			read_half( field );
			read_half( arg_size );
			read_half( generic_id );

			debug( prg, REALM_BYTECODE, "IN_GEN_ITER_FROM_REF "
					"%hd %hd %hd\n", field, arg_size, generic_id );

			ref_t root_ref;
			root_ref.kid = vm_pop_kid();
			root_ref.next = vm_pop_ref();

			/* The kid is the slot that holds the list or the map. */
			if ( *((void**)root_ref.kid) == 0 ) {
				struct generic_info *gi = &prg->rtd->generic_info[generic_id];
				runtime_error( prg, gi->type == GEN_MAP ?
						"for loop over a nil map" :
						"for loop over a nil list" );
			}

			void *mem = vm_get_plocal(exec, field);

			tree_t **stack_root = vm_ptop();
			long root_size = vm_ssize();

			colm_init_list_iter( (generic_iter_t*)mem, stack_root, arg_size,
				root_size, &root_ref, generic_id );

			/* While the loop runs, a change to what it is over stops the
			 * program. */
			*loop_count( prg, (generic_iter_t*)mem ) += 1;
			break;
		}
		case IN_GEN_ITER_UNWIND:
		case IN_GEN_ITER_DESTROY: {
			short field;
			read_half( field );

			generic_iter_t *iter = (generic_iter_t*) vm_get_plocal(exec, field);

			debug( prg, REALM_BYTECODE, "IN_LIST_ITER_DESTROY %d\n", iter->yield_size );

			/* colm_list_iter_destroy() ends an iterator once, setting its type
			 * to 0, so the count goes down once too. */
			if ( (int)iter->type != 0 )
				*loop_count( prg, iter ) -= 1;
			colm_list_iter_destroy( prg, &sp, iter );
			break;
		}
		case IN_LIST_ITER_ADVANCE: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_LIST_ITER_ADVANCE\n" );

			generic_iter_t *iter = (generic_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = colm_list_iter_advance( prg, &sp, iter );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_REV_LIST_ITER_ADVANCE: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_REV_LIST_ITER_ADVANCE\n" );

			generic_iter_t *iter = (generic_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = colm_rev_list_iter_advance( prg, &sp, iter );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_MAP_ITER_ADVANCE: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_MAP_ITER_ADVANCE\n" );

			generic_iter_t *iter = (generic_iter_t*) vm_get_plocal(exec, field);
			tree_t *res = colm_map_iter_advance( prg, &sp, iter );
			//colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_GEN_KITER_GET_CUR_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GEN_KITER_GET_CUR_R\n" );

			/* The current element's key. The loop variable takes a reference
			 * to a tree key, as it does to a tree value. */
			generic_iter_t *iter = (generic_iter_t*) vm_get_plocal(exec, field);
			struct generic_info *gi = &prg->rtd->generic_info[iter->generic_id];
			map_el_t *map_el = (map_el_t*)iter->ref.kid;
			value_t key = colm_value_get( prg, gi->key_type, (value_t)map_el->key );
			vm_push_value( key );
			break;
		}
		case IN_GEN_VITER_GET_CUR_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GEN_VITER_GET_CUR_R\n" );
			
			generic_iter_t *iter = (generic_iter_t*) vm_get_plocal(exec, field);
			value_t value = colm_viter_deref_cur( prg, iter );
			vm_push_value( value );
			break;
		}
		case IN_MATCH: {
			half_t pattern_id;
			read_half( pattern_id );

			debug( prg, REALM_BYTECODE, "IN_MATCH\n" );

			tree_t *tree = vm_pop_tree();

			/* match, require and a switch case with a pattern all come here. */
			if ( tree == 0 )
				runtime_error( prg, "match against a nil tree" );

			/* Run the match, push the result. */
			int root_node = prg->rtd->pat_repl_info[pattern_id].offset;

			/* Bindings are indexed starting at 1. Zero bindId to represent no
			 * binding. We make a space for it here rather than do math at
			 * access them. */
			long num_bindings = prg->rtd->pat_repl_info[pattern_id].num_bindings;
			tree_t *bindings[1+num_bindings];
			memset( bindings, 0, sizeof(tree_t*)*(1+num_bindings) );

			kid_t kid;
			kid.tree = tree;
			kid.next = 0;
			int matched = match_pattern( bindings, prg, root_node, &kid, false );

			if ( !matched )
				memset( bindings, 0, sizeof(tree_t*)*(1+num_bindings) );
			else {
				int b;
				for ( b = 1; b <= num_bindings; b++ )
					assert( bindings[b] != 0 );
			}

			tree_t *result = matched ? tree : 0;
			colm_tree_upref( prg, result );
			vm_push_tree( result ? tree : 0 );
			int b;
			for ( b = 1; b <= num_bindings; b++ ) {
				colm_tree_upref( prg, bindings[b] );
				vm_push_tree( bindings[b] );
			}

			colm_tree_downref( prg, sp, tree );
			break;
		}

		case IN_PROD_NUM: {
			debug( prg, REALM_BYTECODE, "IN_PROD_NUM\n" );

			tree_t *tree = vm_pop_tree();

			/* A switch case that names a production. */
			if ( tree == 0 )
				runtime_error( prg, "match against a nil tree" );

			colm_tree_downref( prg, sp, tree );

			value_t v = tree->prod_num;
			vm_push_value( v );
			break;
		}

		case IN_PRINT_TREE: {
			uchar trim;
			read_byte( trim );

			debug( prg, REALM_BYTECODE, "IN_PRINT_TREE %d\n", (int)trim );

			tree_t *to_send = vm_pop_tree();
			stream_t *stream = vm_pop_stream();

			if ( stream == 0 )
				runtime_error( prg, "send to a nil stream" );

			struct stream_impl *si = stream_to_impl( stream );

			int auto_trim;
			if ( trim == TRIM_YES )
				auto_trim = true;
			else if ( trim == TRIM_NO )
				auto_trim = false;
			else 
				auto_trim = si->funcs->get_option( prg, si, 0 );

			/* What is sent to stderr is written out at once, after what
			 * stdout holds, so the two come out in the order the program
			 * wrote them, even on one pipe, as C++'s cerr does with cout.
			 * See doc/colm/design/std-stream-buffering.md. */
			if ( stream == prg->stderr_val )
				flush_stream( prg, prg->stdout_val );

			si->funcs->print_tree( prg, sp, si, to_send, auto_trim );

			if ( stream == prg->stderr_val )
				flush_stream( prg, stream );

			vm_push_stream( stream );
			colm_tree_downref( prg, sp, to_send );
			break;
		}

		case IN_SEND_TEXT_W: {
			uchar trim;
			read_byte( trim );

			debug( prg, REALM_BYTECODE, "IN_SEND_TEXT_W %d\n", (int)trim );

			tree_t *to_send = vm_pop_tree();
			parser_t *parser = vm_pop_parser();
			parser_check( prg, parser );
			if ( to_send == 0 )
				runtime_error( prg, "sending a nil tree to a parser" );

			struct input_impl *si = input_to_impl( parser->input );

			int auto_trim;
			if ( trim == TRIM_YES )
				auto_trim = true;
			else if ( trim == TRIM_NO )
				auto_trim = false;
			else 
				auto_trim = si->funcs->get_option( prg, si, 0 );

			word_t len = stream_append_text( prg, sp, parser->input, to_send, auto_trim );

			vm_push_parser( parser );

			if ( !exec->WV )
				colm_tree_downref( prg, sp, to_send );
			else {
				rcode_unit_start( exec );
				rcode_code( exec, IN_SEND_TEXT_BKT );
				rcode_word( exec, (word_t) parser );
				rcode_word( exec, (word_t) to_send );
				rcode_word( exec, (word_t) len );
				rcode_unit_term( exec );
			}

			exec->steps = parser->pda_run->steps;
			exec->pcr = PCR_START;
			break;
		}

		case IN_SEND_TEXT_BKT: {
			parser_t *parser;
			tree_t *sent;
			word_t len;
			read_parser( parser );
			read_tree( sent );
			read_word( len );

			debug( prg, REALM_BYTECODE, "IN_SEND_TEXT_BKT\n" );

			struct input_impl *si = input_to_impl( parser->input );
			stream_undo_append_text( prg, sp, si, len );

			colm_tree_downref( prg, sp, sent );
			break;
		}

		case IN_SEND_TREE_W: {
			uchar trim;
			read_byte( trim );

			debug( prg, REALM_BYTECODE, "IN_SEND_TREE_W %d\n", (int)trim );

			tree_t *to_send = vm_pop_tree();
			parser_t *parser = vm_pop_parser();
			parser_check( prg, parser );
			if ( to_send == 0 )
				runtime_error( prg, "sending a nil tree to a parser" );

			struct input_impl *si = input_to_impl( parser->input );

			int auto_trim;
			if ( trim == TRIM_YES )
				auto_trim = true;
			else if ( trim == TRIM_NO )
				auto_trim = false;
			else 
				auto_trim = si->funcs->get_option( prg, si, 0 );

			if ( auto_trim )
				to_send = tree_trim( prg, sp, to_send );

			word_t len = stream_append_tree( prg, sp, parser->input, to_send );

			vm_push_parser( parser );

			if ( !exec->WV )
				colm_tree_downref( prg, sp, to_send );
			else {
				rcode_unit_start( exec );
				rcode_code( exec, IN_SEND_TREE_BKT );
				rcode_word( exec, (word_t) parser );
				rcode_word( exec, (word_t) to_send );
				rcode_word( exec, (word_t) len );
				rcode_unit_term( exec );
			}

			exec->steps = parser->pda_run->steps;
			exec->pcr = PCR_START;
			break;
		}

		case IN_SEND_TREE_BKT: {
			parser_t *parser;
			tree_t *sent;
			word_t len;
			read_parser( parser );
			read_tree( sent );
			read_word( len );

			debug( prg, REALM_BYTECODE, "IN_SEND_TREE_BKT\n" );

			struct input_impl *si = input_to_impl( parser->input );
			stream_undo_append_tree( prg, sp, si, sent, len );

			colm_tree_downref( prg, sp, sent );
			break;
		}

		case IN_SEND_NOTHING: {
			parser_t *parser = vm_pop_parser();
			parser_check( prg, parser );
			vm_push_parser( parser );
			exec->steps = parser->pda_run->steps;
			exec->pcr = PCR_START;
			break;
		}
		case IN_SEND_STREAM_W: {
			debug( prg, REALM_BYTECODE, "IN_SEND_STREAM_W\n" );

			stream_t *to_send = vm_pop_stream();
			parser_t *parser = vm_pop_parser();
			parser_check( prg, parser );
			if ( to_send == 0 )
				runtime_error( prg, "sending a nil stream to a parser" );

			word_t len = stream_append_stream( prg, sp, parser->input, to_send );

			vm_push_parser( parser );

			if ( exec->WV ) {
				rcode_unit_start( exec );
				rcode_code( exec, IN_SEND_STREAM_BKT );
				rcode_word( exec, (word_t) parser );
				rcode_word( exec, (word_t) to_send );
				rcode_word( exec, (word_t) len );
				rcode_unit_term( exec );
			}

			exec->steps = parser->pda_run->steps;
			exec->pcr = PCR_START;

			break;
		}

		case IN_SEND_STREAM_BKT: {
			parser_t *parser;
			tree_t *sent;
			word_t len;
			read_parser( parser );
			read_tree( sent );
			read_word( len );

			debug( prg, REALM_BYTECODE, "IN_SEND_STREAM_BKT\n" );

			struct input_impl *si = input_to_impl( parser->input );
			stream_undo_append_stream( prg, sp, si, sent, len );
			break;
		}

		case IN_SEND_EOF_W: {
			struct input_impl *si;

			debug( prg, REALM_BYTECODE, "IN_SEND_EOF_W\n" );
			parser_t *parser = vm_pop_parser();
			parser_check( prg, parser );
			vm_push_parser( parser );

			si = input_to_impl( parser->input );
			si->funcs->set_eof_mark( prg, si, true );

			if ( exec->WV ) {
				rcode_unit_start( exec );
				rcode_code( exec, IN_SEND_EOF_BKT );
				rcode_word( exec, (word_t) parser );
				rcode_unit_term( exec );
			}

			exec->steps = parser->pda_run->steps;
			exec->pcr = PCR_START;
			break;
		}

		case IN_SEND_EOF_BKT: {
			parser_t *parser;
			read_parser( parser );

			debug( prg, REALM_BYTECODE, "IN_SEND_EOF_BKT\n" );

			struct input_impl *si = input_to_impl( parser->input );
			si->funcs->set_eof_mark( prg, si, false );
			break;
		}

		case IN_INPUT_CLOSE_WC: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_CLOSE_WC\n" );

			stream_t *stream = vm_pop_stream();
			if ( stream == 0 )
				runtime_error( prg, "closing a nil stream" );
			struct stream_impl *si = stream->impl;

			si->funcs->close_stream( prg, si );

			vm_push_stream( stream );
			break;
		}
		case IN_INPUT_AUTO_TRIM_WC: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_AUTO_TRIM_WC\n" );

			stream_t *stream = vm_pop_stream();
			value_t auto_trim = vm_pop_value();
			if ( stream == 0 )
				runtime_error( prg, "setting auto_trim on a nil stream" );
			struct stream_impl *si = stream->impl;

			si->funcs->set_option( prg, si, 0, (long) auto_trim );

			vm_push_stream( stream );
			break;
		}
		case IN_IINPUT_AUTO_TRIM_WC: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_AUTO_TRIM_WC\n" );

			input_t *input = vm_pop_input();
			value_t auto_trim = vm_pop_value();
			struct input_impl *ii = input->impl;

			ii->funcs->set_option( prg, ii, 0, (long) auto_trim );

			vm_push_input( input );
			break;
		}

		case IN_SET_ERROR: {
			debug( prg, REALM_BYTECODE, "IN_SET_ERROR\n" );

			tree_t *error = vm_pop_tree();
			colm_tree_downref( prg, sp, prg->error );
			prg->error = error;
			break;
		}

		case IN_GET_ERROR: {
			debug( prg, REALM_BYTECODE, "IN_GET_ERROR\n" );

			vm_pop_tree();
			colm_tree_upref( prg, prg->error );
			vm_push_tree( prg->error );
			break;
		}

		/* stream:
		 *   Push value and stash current on IN_PCR_CALL. The instructions
		 *   exectued by a call need access to the stream the parser was called
		 *   with. We need to preserver the stream for the caller, so we push
		 *   first set it to the current stream.
		 * pcr:
		 *   Need to preserve the pcr value between pda run invocations. Push
		 *   current pcr value and start fresh with a new value on PCR_CALL.
		 * steps:
		 *   Init from the PDA run when we start to parse. Need to preserve the
		 *   starting steps value from the start of parsing to the moment we
		 *   write the backtrack instruction. Start fresh with a private value
		 *   on a PCR_CALL by pushing and initializing. */

		case IN_PARSE_INIT_BKT: {
			debug( prg, REALM_BYTECODE, "IN_PARSE_INIT_BKT\n" );

			parser_t *parser;
			word_t steps;
			word_t low;

			read_parser( parser );
			read_word( steps );
			read_word( low );

			/* Backtracking over a send to a parser whose parse is stopped
			 * for an action of it, as a parse an action sends to can, would
			 * start a second parse of it too. */
			if ( parser->pda_run->suspended )
				runtime_error( prg, "backtracking over a send to a parser "
						"while one of its actions runs" );

			vm_push_parser( parser );

			exec->steps = steps;
			if ( (long)low == -1 ) {
				/* The parse of the send failed, backing up as far as it
				 * could. Take the failure back, and back nothing up. */
				colm_parse_undo_fail( prg, sp, parser->pda_run );
				exec->steps = parser->pda_run->steps;
			}
			else if ( (long)low <= (long)steps ) {
				/* The parse of the send backed up to where the send began,
				 * and maybe on into the text of earlier sends, where it can
				 * take another path. Back up below the lowest point it went
				 * to, where the parser is as it was before the send. What it
				 * read above that point goes back on its input, and its next
				 * send parses it again. */
				exec->steps = (long)low > 0 ? (long)low - 1 : 0;
			}
			exec->pcr = PCR_START;
			break;
		}

		case IN_LOAD_RETVAL: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_RETVAL\n" );
			vm_push_tree( exec->ret_val );
			break;
		}

		case IN_PCR_RET: {
			debug( prg, REALM_BYTECODE, "IN_PCR_RET\n" );

			if ( exec->frame_id >= 0 ) {
				struct frame_info *fi = &prg->rtd->frame_info[exec->frame_id];
				release_locals( prg, sp, exec->frame_ptr, fi );
				debug( prg, REALM_BYTECODE, "RET: %d\n", fi->frame_size );

				vm_popn( fi->frame_size );
			}

			instr = pcr_return( prg, exec, &sp );

			assert( instr != 0 );
			break;
		}

		case IN_PCR_END_DECK: {
			debug( prg, REALM_BYTECODE, "IN_PCR_END_DECK\n" );
			exec->parser->pda_run->on_deck = false;
			break;
		}

		case IN_PARSE_FRAG_W: {
			parser_t *parser = vm_pop_parser();
			vm_push_parser( parser );

			debug( prg, REALM_BYTECODE, "IN_PARSE_FRAG_W\n" );

			exec->pcr = colm_parse_frag( prg, sp, parser->pda_run,
					parser->input, exec->pcr );

			/* If done, jump to the terminating instruction, otherwise fall
			 * through to call some code, then jump back here. */
			if ( exec->pcr != PCR_DONE )
				instr = pcr_call( prg, exec, &sp, instr, parser );
			else {
				/* Skip the unwind code. It is for an exit in a parser action
				 * (see FN_EXIT). */
				instr = skip_unwind( instr );

				if ( exec->WV ) {
					rcode_unit_start( exec );

					rcode_code( exec, IN_PARSE_INIT_BKT );
					rcode_word( exec, (word_t)parser );
					rcode_word( exec, (word_t)exec->steps );
					rcode_word( exec, (word_t)parser->pda_run->low_steps );
					rcode_code( exec, IN_PARSE_FRAG_BKT );
					rcode_unit_term( exec );
				}
			}
			break;
		}

		case IN_PARSE_FRAG_BKT: {
			parser_t *parser = vm_pop_parser();
			vm_push_parser( parser );

			debug( prg, REALM_BYTECODE, "IN_PARSE_FRAG_BKT\n" );

			exec->pcr = colm_parse_undo_frag( prg, sp, parser->pda_run,
					parser->input, exec->pcr, exec->steps );

			if ( exec->pcr != PCR_DONE )
				instr = pcr_call( prg, exec, &sp, instr, parser );
			else {
				vm_pop_parser();
			}
			break;
		}

		case IN_REDUCE_COMMIT: {
			parser_t *parser = vm_pop_parser();
			vm_push_parser( parser );

			debug( prg, REALM_BYTECODE, "IN_REDUCE_COMMIT\n" );

			colm_parse_reduce_commit( prg, sp, parser->pda_run );
			break;
		}

		case IN_INPUT_PULL_WV: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PULL_WV\n" );

			input_t *input = vm_pop_input();
			tree_t *len = vm_pop_tree();
			if ( input == 0 )
				runtime_error( prg, "pull from a nil input" );
			tree_t *string = stream_pull_bc( prg, sp, 0, input, len );
			colm_tree_upref( prg, string );
			vm_push_tree( string );

			/* Single unit. */
			colm_tree_upref( prg, string );
			rcode_code( exec, IN_INPUT_PULL_BKT );
			rcode_word( exec, (word_t) string );
			rcode_unit_term( exec );

			//colm_tree_downref( prg, sp, len );
			break;
		}

		case IN_INPUT_PULL_WC: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PULL_WC\n" );

			input_t *input = vm_pop_input();
			tree_t *len = vm_pop_tree();
			if ( input == 0 )
				runtime_error( prg, "pull from a nil input" );
			tree_t *string = stream_pull_bc( prg, sp, 0, input, len );
			colm_tree_upref( prg, string );
			vm_push_tree( string );

			//colm_tree_downref( prg, sp, len );
			break;
		}
		case IN_INPUT_PULL_BKT: {
			tree_t *string;
			read_tree( string );

			input_t *input = vm_pop_input();

			debug( prg, REALM_BYTECODE, "IN_INPUT_PULL_BKT\n" );

			undo_pull( prg, input, string );
			colm_tree_downref( prg, sp, string );
			break;
		}
		case IN_STREAM_PULL_WV: {
			debug( prg, REALM_BYTECODE, "IN_STREAM_PULL_WV\n" );

			stream_t *stream = vm_pop_stream();
			tree_t *len = vm_pop_tree();
			if ( stream == 0 )
				runtime_error( prg, "pull from a nil stream" );
			tree_t *string = stream_pull_stream_bc( prg, stream, len );
			colm_tree_upref( prg, string );
			vm_push_tree( string );

			/* Single unit. */
			colm_tree_upref( prg, string );
			rcode_code( exec, IN_STREAM_PULL_BKT );
			rcode_word( exec, (word_t) string );
			rcode_unit_term( exec );
			break;
		}
		case IN_STREAM_PULL_WC: {
			debug( prg, REALM_BYTECODE, "IN_STREAM_PULL_WC\n" );

			stream_t *stream = vm_pop_stream();
			tree_t *len = vm_pop_tree();
			if ( stream == 0 )
				runtime_error( prg, "pull from a nil stream" );
			tree_t *string = stream_pull_stream_bc( prg, stream, len );
			colm_tree_upref( prg, string );
			vm_push_tree( string );
			break;
		}
		case IN_STREAM_PULL_BKT: {
			tree_t *string;
			read_tree( string );

			stream_t *stream = vm_pop_stream();

			debug( prg, REALM_BYTECODE, "IN_STREAM_PULL_BKT\n" );

			undo_pull_stream( prg, stream, string );
			colm_tree_downref( prg, sp, string );
			break;
		}
		case IN_INPUT_PUSH_WV: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_WV\n" );

			input_t *input = vm_pop_input();
			tree_t *tree = vm_pop_tree();
			long len = input_push( prg, sp, input, tree, false );
			vm_push_tree( 0 );

			/* Single unit. */
			rcode_code( exec, IN_INPUT_PUSH_BKT );
			rcode_word( exec, len );
			rcode_unit_term( exec );

			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_INPUT_PUSH_WC: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_WC\n" );

			input_t *input = vm_pop_input();
			tree_t *tree = vm_pop_tree();
			input_push( prg, sp, input, tree, false );
			vm_push_tree( 0 );

			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_INPUT_PUSH_IGNORE_WV: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_IGNORE_WV\n" );

			input_t *input = vm_pop_input();
			tree_t *tree = vm_pop_tree();
			long len = input_push( prg, sp, input, tree, true );
			vm_push_tree( 0 );

			/* Single unit end. */
			rcode_code( exec, IN_INPUT_PUSH_BKT );
			rcode_word( exec, len );
			rcode_unit_term( exec );

			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_INPUT_PUSH_IGNORE_WC: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_IGNORE_WC\n" );

			input_t *input = vm_pop_input();
			tree_t *tree = vm_pop_tree();
			input_push( prg, sp, input, tree, true );
			vm_push_tree( 0 );

			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_INPUT_PUSH_BKT: {
			word_t len;
			read_word( len );

			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_BKT %d\n", len );

			input_t *input = vm_pop_input();
			input_undo_push( prg, sp, input_to_impl( input ), len );
			break;
		}
		case IN_INPUT_PUSH_STREAM_WV: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_STREAM_WV\n" );

			input_t *input = vm_pop_input();
			stream_t *to_push = vm_pop_stream();
			if ( to_push == 0 )
				runtime_error( prg, "pushing a nil stream" );
			input_push_stream( prg, sp, input_to_impl( input ), to_push );
			vm_push_tree( 0 );

			/* Single unit end. */
			rcode_code( exec, IN_INPUT_PUSH_STREAM_BKT );
			rcode_unit_term( exec );
			break;
		}
		case IN_INPUT_PUSH_STREAM_WC: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_STREAM_WC\n" );

			input_t *input = vm_pop_input();
			stream_t *to_push = vm_pop_stream();
			if ( to_push == 0 )
				runtime_error( prg, "pushing a nil stream" );
			input_push_stream( prg, sp, input_to_impl( input ), to_push );
			vm_push_tree( 0 );
			break;
		}
		case IN_INPUT_PUSH_STREAM_BKT: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_STREAM_BKT\n" );

			input_t *input = vm_pop_input();
			input_undo_push_stream( prg, sp, input_to_impl( input ) );
			break;
		}
		case IN_CONS_GENERIC: {
			half_t generic_id;
			half_t stop_id;
			read_half( generic_id );
			read_half( stop_id );

			debug( prg, REALM_BYTECODE, "IN_CONS_GENERIC %hd %hd\n", generic_id, stop_id );

			struct_t *gen = colm_construct_generic( prg, generic_id, stop_id );
			vm_push_struct( gen );
			break;
		}
		case IN_CONS_REDUCER: {
			half_t generic_id;
			half_t reducer_id;
			read_half( generic_id );
			read_half( reducer_id );

			debug( prg, REALM_BYTECODE, "IN_CONS_REDUCER %hd\n", generic_id );

			struct_t *gen = colm_construct_reducer( prg, generic_id, reducer_id );
			vm_push_struct( gen );
			break;
		}
		case IN_CONS_OBJECT: {
			half_t lang_el_id;
			read_half( lang_el_id );

			debug( prg, REALM_BYTECODE, "IN_CONS_OBJECT %hd\n", lang_el_id );

			tree_t *repl_tree = colm_construct_object( prg, 0, 0, lang_el_id );
			vm_push_tree( repl_tree );
			break;
		}
		case IN_CONSTRUCT: {
			half_t pattern_id;
			read_half( pattern_id );

			debug( prg, REALM_BYTECODE, "IN_CONSTRUCT\n" );

			//struct lang_el_info *lelInfo = prg->rtd->lelInfo;
			//struct pat_cons_node *nodes = prg->rtd->patReplNodes;
			int root_node = prg->rtd->pat_repl_info[pattern_id].offset;

			/* Note that bindIds are indexed at one. Add one spot for them. */
			int num_bindings = prg->rtd->pat_repl_info[pattern_id].num_bindings;
			tree_t *bindings[1+num_bindings];

			int b;
			for ( b = 1; b <= num_bindings; b++ ) {
				bindings[b] = vm_pop_tree();
				assert( bindings[b] != 0 );
			}

			tree_t *repl_tree = colm_construct_tree( prg, 0, bindings, root_node );

			vm_push_tree( repl_tree );
			break;
		}
		case IN_CONSTRUCT_TERM: {
			half_t token_id;
			read_half( token_id );

			debug( prg, REALM_BYTECODE, "IN_CONSTRUCT_TERM\n" );

			/* Pop the string we are constructing the token from. */
			str_t *str = vm_pop_string();
			tree_t *res = colm_construct_term( prg, token_id, str->value );
			colm_tree_upref( prg, res );
			vm_push_tree( res );
			break;
		}
		case IN_MAKE_TOKEN: {
			uchar nargs;
			int i;
			read_byte( nargs );

			debug( prg, REALM_BYTECODE, "IN_MAKE_TOKEN\n" );

			tree_t *arg[nargs];
			for ( i = nargs-1; i >= 0; i-- )
				arg[i] = vm_pop_tree();
			if ( arg[1] == 0 )
				runtime_error( prg, "make_token with a nil str" );

			tree_t *result = colm_construct_token( prg, arg, nargs );
			for ( i = 1; i < nargs; i++ )
				colm_tree_downref( prg, sp, arg[i] );
			vm_push_tree( result );
			break;
		}
		case IN_MAKE_TREE: {
			uchar nargs;
			int i;
			read_byte( nargs );

			debug( prg, REALM_BYTECODE, "IN_MAKE_TREE\n" );

			tree_t *arg[nargs];
			for ( i = nargs-1; i >= 0; i-- )
				arg[i] = vm_pop_tree();

			/* make_tree makes a def or an il. A token or a str has text of its
			 * own, which make_tree can't give it. */
			long id = (long)(value_t)arg[0];
			if ( id < prg->rtd->first_non_term_id && id != LEL_ID_IGNORE )
				runtime_error( prg, "make_tree of a token type or str" );

			/* Each argument after the type is a child, and a child can't be nil. */
			for ( i = 1; i < nargs; i++ ) {
				if ( arg[i] == 0 )
					runtime_error( prg, "make_tree with a nil child" );
			}

			tree_t *result = make_tree( prg, arg, nargs );
			for ( i = 1; i < nargs; i++ )
				colm_tree_downref( prg, sp, arg[i] );

			vm_push_tree( result );
			break;
		}
		case IN_TREE_CAST: {
			half_t lang_el_id;
			read_half( lang_el_id );

			debug( prg, REALM_BYTECODE, "IN_TREE_CAST %hd\n", lang_el_id );

			tree_t *tree = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "cast of a nil tree" );

			/* An any holds a tree of any type, so a cast to any gives the
			 * tree as it is. */
			if ( lang_el_id == prg->rtd->any_id ) {
				vm_push_tree( tree );
				break;
			}

			/* A cast keeps to its kind, which only shows here for a cast of an
			 * any. A token type takes a tree with text of its own, a token or a
			 * str. A def type takes one without. */
			int to_token = lang_el_id < prg->rtd->first_non_term_id;
			if ( to_token && tree->tokdata == 0 ) {
				runtime_error( prg, tree->id == LEL_ID_IGNORE ?
						"cast of an il to a token type" :
						"cast of a def to a token type" );
			}
			if ( !to_token && tree->tokdata != 0 )
				runtime_error( prg, "cast of a token or str to a def type" );

			tree_t *res = cast_tree( prg, lang_el_id, tree );
			colm_tree_upref( prg, res );
			colm_tree_downref( prg, sp, tree );
			vm_push_tree( res );
			break;
		}
		case IN_PTR_ACCESS_WV: {
			debug( prg, REALM_BYTECODE, "IN_PTR_ACCESS_WV\n" );

			struct_t *ptr = vm_pop_struct();
			vm_push_struct( ptr );

			/* This is an initial global load. Need to reverse execute it. */
			rcode_unit_start( exec );
			rcode_code( exec, IN_PTR_ACCESS_BKT );
			rcode_word( exec, (word_t) ptr );
			break;
		}
		case IN_PTR_ACCESS_BKT: {
			word_t p;
			read_word( p );

			debug( prg, REALM_BYTECODE, "IN_PTR_ACCESS_BKT\n" );

			struct_t *ptr = (struct_t*)p;
			vm_push_type( struct_t *, ptr );
			break;
		}
		case IN_REF_FROM_LOCAL: {
			short int field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_REF_FROM_LOCAL %hd\n", field );

			/* First push the null next pointer, then the kid pointer. */
			kid_t *kid = (kid_t*)vm_get_plocal(exec, field);
			vm_contiguous( 2 );
			vm_push_ref( 0 );
			vm_push_kid( kid );
			break;
		}
		case IN_REF_FROM_REF: {
			short int field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_REF_FROM_REF %hd\n", field );

			ref_t *ref = (ref_t*)vm_get_plocal(exec, field);
			vm_contiguous( 2 );
			vm_push_ref( ref );
			vm_push_kid( ref->kid );
			break;
		}
		case IN_REF_FROM_QUAL_REF: {
			short int back;
			short int field;
			read_half( back );
			read_half( field );
			half_t obj_id;
			read_half( obj_id );

			debug( prg, REALM_BYTECODE, "IN_REF_FROM_QUAL_REF\n" );

			ref_t *ref = (ref_t*)(sp + back);

			/* A nil tree has no attributes. A child the production of its
			 * parent doesn't have gives no kid. */
			if ( ref->kid == 0 || ref->kid->tree == 0 )
				runtime_error( prg, "reading an attribute of a nil tree" );

			tree_t *obj = ref->kid->tree;
			check_attr_type( prg, obj, obj_id, "reading an attribute of a tree of another type" );
			kid_t *attr_kid = get_field_kid( obj, field );

			vm_contiguous( 2 );
			vm_push_ref( ref );
			vm_push_kid( attr_kid );
			break;
		}
		case IN_RHS_REF_FROM_QUAL_REF: {
			short int back;
			int i, done = 0;
			uchar len;

			read_half( back );

			debug( prg, REALM_BYTECODE, "IN_RHS_REF_FROM_QUAL_REF\n" );

			ref_t *ref = (ref_t*)(sp + back);

			/* A nil tree has no children. A child the production of its
			 * parent doesn't have gives no kid. */
			if ( ref->kid == 0 || ref->kid->tree == 0 )
				runtime_error( prg, "reading a child of a nil tree" );

			tree_t *obj = ref->kid->tree;
			kid_t *attr_kid = 0;

			read_byte( len );
			for ( i = 0; i < len; i++ ) {
				uchar prod_num, child_num;
				read_byte( prod_num );
				read_byte( child_num );
				if ( !done && obj->prod_num == prod_num ) {
					attr_kid = get_rhs_el_kid( prg, obj, child_num );
					done = 1;
				}
			}

			vm_contiguous( 2 );
			vm_push_ref( ref );
			vm_push_kid( attr_kid );
			break;
		}
		case IN_REF_FROM_BACK: {
			short int back;
			read_half( back );

			debug( prg, REALM_BYTECODE, "IN_REF_FROM_BACK %hd\n", back );

			kid_t *ptr = (kid_t*)(sp + back);

			vm_contiguous( 2 );
			vm_push_ref( 0 );
			vm_push_kid( ptr );
			break;
		}
		case IN_TRITER_REF_FROM_CUR: {
			short int field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_TRITER_REF_FROM_CUR\n" );

			/* Push the next pointer first, then the kid. */
			tree_iter_t *iter = (tree_iter_t*) vm_get_plocal(exec, field);
			ref_t *ref = &iter->ref;
			vm_contiguous( 2 );
			vm_push_ref( ref );
			vm_push_kid( iter->ref.kid );
			break;
		}
		case IN_UITER_REF_FROM_CUR: {
			short int field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_UITER_REF_FROM_CUR\n" );

			/* Push the next pointer first, then the kid. */
			user_iter_t *uiter = (user_iter_t*) vm_get_local(exec, field);
			vm_contiguous( 2 );
			vm_push_ref( uiter->ref.next );
			vm_push_kid( uiter->ref.kid );
			break;
		}
		case IN_GET_TOKEN_DATA_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_TOKEN_DATA_R\n" );

			tree_t *tree = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "reading the data of a nil token" );
			if ( tree->tokdata == 0 )
				runtime_error( prg, "reading the data of a tree that isn't a token" );
			head_t *data = string_copy( prg, tree->tokdata );
			tree_t *str = construct_string( prg, data );
			colm_tree_upref( prg, str );
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_SET_TOKEN_DATA_WC: {
			debug( prg, REALM_BYTECODE, "IN_SET_TOKEN_DATA_WC\n" );

			tree_t *tree = vm_pop_tree();
			tree_t *val = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "setting the data of a nil token" );
			if ( val == 0 )
				runtime_error( prg, "setting the data of a token to a nil str" );
			head_t *head = string_copy( prg, ((str_t*)val)->value );
			string_free( prg, tree->tokdata );
			tree->tokdata = head;

			colm_tree_downref( prg, sp, tree );
			colm_tree_downref( prg, sp, val );
			break;
		}
		case IN_SET_TOKEN_DATA_WV: {
			debug( prg, REALM_BYTECODE, "IN_SET_TOKEN_DATA_WV\n" );

			tree_t *tree = vm_pop_tree();
			tree_t *val = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "setting the data of a nil token" );
			if ( val == 0 )
				runtime_error( prg, "setting the data of a token to a nil str" );

			head_t *oldval = tree->tokdata;
			head_t *head = string_copy( prg, ((str_t*)val)->value );
			tree->tokdata = head;

			/* Set up reverse code. Needs no args. */
			rcode_code( exec, IN_SET_TOKEN_DATA_BKT );
			rcode_word( exec, (word_t)oldval );
			rcode_unit_term( exec );

			colm_tree_downref( prg, sp, tree );
			colm_tree_downref( prg, sp, val );
			break;
		}
		case IN_SET_TOKEN_DATA_BKT: {
			debug( prg, REALM_BYTECODE, "IN_SET_TOKEN_DATA_BKT \n" );

			word_t oldval;
			read_word( oldval );

			tree_t *tree = vm_pop_tree();
			head_t *head = (head_t*)oldval;
			string_free( prg, tree->tokdata );
			tree->tokdata = head;
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_GET_TOKEN_FILE_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_TOKEN_FILE_R\n" );
			tree_t *tree = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "reading the file of a nil token" );
			if ( tree->tokdata == 0 )
				runtime_error( prg, "reading the file of a tree that isn't a token" );
			tree_t *str = 0;
			if ( tree->tokdata->location != 0 &&
					tree->tokdata->location->name != 0 ) {
				const char *fn = tree->tokdata->location->name;
				size_t fnlen = strlen( fn );
				head_t *data = string_alloc_full( prg, fn, fnlen );
				str = construct_string( prg, data );
				colm_tree_upref( prg, str );
			}
			vm_push_tree( str );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_GET_TOKEN_LINE_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_TOKEN_LINE_R\n" );

			tree_t *tree = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "reading the line of a nil token" );
			if ( tree->tokdata == 0 )
				runtime_error( prg, "reading the line of a tree that isn't a token" );
			value_t integer = 0;
			if ( tree->tokdata->location )
				integer = tree->tokdata->location->line;
			vm_push_value( integer );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_GET_TOKEN_COL_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_TOKEN_COL_R\n" );

			tree_t *tree = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "reading the col of a nil token" );
			if ( tree->tokdata == 0 )
				runtime_error( prg, "reading the col of a tree that isn't a token" );
			value_t integer = 0;
			if ( tree->tokdata->location )
				integer = tree->tokdata->location->column;
			vm_push_value( integer );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_GET_TOKEN_POS_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_TOKEN_POS_R\n" );

			tree_t *tree = vm_pop_tree();
			if ( tree == 0 )
				runtime_error( prg, "reading the pos of a nil token" );
			if ( tree->tokdata == 0 )
				runtime_error( prg, "reading the pos of a tree that isn't a token" );
			value_t integer = 0;
			if ( tree->tokdata->location )
				integer = tree->tokdata->location->byte;
			vm_push_value( integer );
			colm_tree_downref( prg, sp, tree );
			break;
		}
		case IN_GET_MATCH_LENGTH_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_MATCH_LENGTH_R\n" );

			value_t integer = string_length(exec->parser->pda_run->tokdata);
			vm_push_value( integer );
			break;
		}
		case IN_GET_MATCH_TEXT_R: {
			debug( prg, REALM_BYTECODE, "IN_GET_MATCH_TEXT_R\n" );

			head_t *s = string_copy( prg, exec->parser->pda_run->tokdata );
			tree_t *tree = construct_string( prg, s );
			colm_tree_upref( prg, tree );
			vm_push_tree( tree );
			break;
		}
		case IN_LIST_LENGTH: {
			debug( prg, REALM_BYTECODE, "IN_LIST_LENGTH\n" );

			list_t *list = vm_pop_list();
			if ( list == 0 )
				runtime_error( prg, "length of a nil list" );
			long len = colm_list_length( list );
			value_t res = len;
			vm_push_value( res );
			break;
		}
		case IN_GET_VLIST_MEM_R: {
			short gen_id, field;
			read_half( gen_id );
			read_half( field );

			debug( prg, REALM_BYTECODE, 
					"IN_GET_VLIST_MEM_R %hd %hd\n", gen_id, field );

			list_t *list = vm_pop_list();
			if ( list == 0 ) {
				runtime_error( prg, field == 0 ? "reading the head of a nil list" :
						"reading the tail of a nil list" );
			}
			if ( list->list_len == 0 ) {
				runtime_error( prg, field == 0 ? "reading the head of an empty list" :
						"reading the tail of an empty list" );
			}

			struct_t *el = colm_list_get( prg, list, gen_id, field );

			/* The value pushed is a reference of its own, when it is a tree,
			 * as the value a pop gives is. */
			value_t val = colm_struct_get_field( el, value_t, 0 );
			val = colm_value_get( prg, list->generic_info->value_type, val );
			vm_push_value( val );
			break;
		}
		case IN_GET_PARSER_STREAM: {
			debug( prg, REALM_BYTECODE, "IN_GET_PARSER_STREAM\n" );
			parser_t *parser = vm_pop_parser();
			if ( parser == 0 )
				runtime_error( prg, "reading the input of a nil parser" );
			vm_push_input( parser->input );
			break;
		}
		case IN_GET_PARSER_MEM_R: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_PARSER_MEM_R %hd\n", field );

			parser_t *parser = vm_pop_parser();
			if ( parser == 0 ) {
				runtime_error( prg, field == 0 ?
						"reading the tree of a nil parser" :
						"reading the error of a nil parser" );
			}

			/* A parser has a tree to give once it has taken the end of its
			 * input: then the end-of-input token is on top of its stack,
			 * with the tree under it. Until then its stack holds the parse
			 * so far, and no tree of its type. eof_term_recvd says only that
			 * the end was scanned. It is set before a preeof block runs, and
			 * before the end of input's reductions, whose actions run with
			 * the parse unfinished. A failed parse reads as nil, whether or
			 * not the input has ended. A parse_stop statement's parser
			 * (stop_target > 0) never takes the end of its input, and is
			 * left as it is. */
			if ( field == 0 && parser->pda_run->stop_target == 0 &&
					!parser->pda_run->parse_error &&
					( !parser->pda_run->eof_term_recvd ||
					parser->pda_run->stack_top->id !=
					prg->rtd->eof_lel_ids[parser->pda_run->parser_id] ) )
			{
				runtime_error( prg, "reading the tree of a parser "
						"before its input has ended" );
			}

			tree_t *val = get_parser_mem( parser, field );

			colm_tree_upref( prg, val );
			vm_push_tree( val );
			break;
		}

		case IN_MAP_LENGTH: {
			debug( prg, REALM_BYTECODE, "IN_MAP_LENGTH\n" );

			tree_t *obj = vm_pop_tree();
			if ( obj == 0 )
				runtime_error( prg, "length of a nil map" );
			long len = map_length( (map_t*)obj );
			value_t res = len;
			vm_push_value( res );
			break;
		}

		case IN_STASH_ARG: {
			half_t pos;
			half_t size;
			read_half( pos );
			read_half( size );

			debug( prg, REALM_BYTECODE, "IN_STASH_ARG %hd %hd\n", pos, size );

			while ( size > 0 ) {
				value_t v = vm_pop_value();
				((value_t*)exec->call_args)[pos] = v;
				size -= 1;
				pos += 1;
			}

			break;
		}

		case IN_PREP_ARGS: {
			half_t size;
			read_half( size );

			debug( prg, REALM_BYTECODE, "IN_PREP_ARGS %hd\n", size );

			vm_push_type( tree_t**, exec->call_args );
			vm_pushn( size );
			exec->call_args = vm_ptop();
			memset( vm_ptop(), 0, sizeof(word_t) * size );
			break;
		}

		case IN_CLEAR_ARGS: {
			half_t size;
			read_half( size );

			debug( prg, REALM_BYTECODE, "IN_CLEAR_ARGS %hd\n", size );

			vm_popn( size );
			exec->call_args = vm_pop_type( tree_t** );
			break;
		}

		case IN_HOST: {
			half_t func_id;
			read_half( func_id );

			debug( prg, REALM_BYTECODE, "IN_HOST %hd\n", func_id );

			sp = prg->rtd->host_call( prg, func_id, sp );
			break;
		}
		case IN_CALL_WV: {
			half_t func_id;
			read_half( func_id );

			struct function_info *fi = &prg->rtd->function_info[func_id];
			struct frame_info *fr = &prg->rtd->frame_info[fi->frame_id];

			debug( prg, REALM_BYTECODE, "IN_CALL_WV %s\n", fr->name );

			/* The call's unwind code says what lies under its frame. */
			if ( checking_words() )
				check_call_words( prg, exec, sp, instr );

			vm_contiguous( FR_AA + fi->frame_size );

			vm_push_type( tree_t**, exec->call_args );
			vm_push_value( 0 ); /* Return value. */
			vm_push_type( code_t*, instr );
			vm_push_type( tree_t**, exec->frame_ptr );
			vm_push_type( long, exec->frame_id );

			instr = fr->codeWV;
			exec->frame_id = fi->frame_id;

			exec->frame_ptr = vm_ptop();
			vm_pushn( fr->frame_size );
			memset( vm_ptop(), 0, sizeof(word_t) * fr->frame_size );
			break;
		}
		case IN_CALL_WC: {
			half_t func_id;
			read_half( func_id );

			struct function_info *fi = &prg->rtd->function_info[func_id];
			struct frame_info *fr = &prg->rtd->frame_info[fi->frame_id];

			debug( prg, REALM_BYTECODE, "IN_CALL_WC %s %d\n", fr->name, fr->frame_size );

			/* The call's unwind code says what lies under its frame. */
			if ( checking_words() )
				check_call_words( prg, exec, sp, instr );

			vm_contiguous( FR_AA + fi->frame_size );

			vm_push_type( tree_t**, exec->call_args );
			vm_push_value( 0 ); /* Return value. */
			vm_push_type( code_t*, instr );
			vm_push_type( tree_t**, exec->frame_ptr );
			vm_push_type( long, exec->frame_id );

			instr = fr->codeWC;
			exec->frame_id = fi->frame_id;

			exec->frame_ptr = vm_ptop();
			vm_pushn( fr->frame_size );
			memset( vm_ptop(), 0, sizeof(word_t) * fr->frame_size );
			break;
		}
		case IN_YIELD: {
			debug( prg, REALM_BYTECODE, "IN_YIELD\n" );

			/* A yield in a function that no iterator called: there is no
			 * iterator to give the value to. */
			if ( exec->iframe_ptr == 0 )
				runtime_error( prg, "yield outside an iterator" );

			kid_t *kid = vm_pop_kid();
			ref_t *next = vm_pop_ref();
			user_iter_t *uiter = (user_iter_t*) vm_plocal_iframe( IFR_AA );

			if ( kid == 0 || kid->tree == 0 ||
					kid->tree->id == uiter->search_id || 
					uiter->search_id == prg->rtd->any_id )
			{
				/* A function the iterator called yields. Keep its frame id
				 * on the stack, for IN_UITER_ADVANCE, and go back to the
				 * loop's. */
				if ( exec->frame_ptr != exec->iframe_ptr ) {
					vm_push_type( long, exec->frame_id );
					exec->frame_id = (long) vm_local_iframe( IFR_RFD );
				}

				/* Store the yielded value. */
				uiter->ref.kid = kid;
				uiter->ref.next = next;
				uiter->yield_size = vm_ssize() - uiter->root_size;
				uiter->resume = instr;  /* At the yield's unwind code. */
				uiter->frame = exec->frame_ptr;

				/* Restore the instruction and frame pointer. The loop goes on
				 * after the unwind code of its advance. */
				instr = (code_t*) vm_local_iframe(IFR_RIN);
				exec->frame_ptr = (tree_t**) vm_local_iframe(IFR_RFR);
				exec->iframe_ptr = (tree_t**) vm_local_iframe(IFR_RIF);
				instr = skip_unwind( instr );

				/* Return the yield result on the top of the stack. */
				tree_t *result = uiter->ref.kid != 0 ? prg->true_val : prg->false_val;
				//colm_tree_upref( prg, result );
				vm_push_tree( result );
			}
			else {
				instr = skip_unwind( instr );
			}
			break;
		}
		case IN_UITER_CREATE_WV: {
			short field;
			half_t func_id, search_id;
			read_half( field );
			read_half( func_id );
			read_half( search_id );

			debug( prg, REALM_BYTECODE, "IN_UITER_CREATE_WV\n" );

			struct function_info *fi = prg->rtd->function_info + func_id;

			vm_contiguous( (sizeof(user_iter_t) / sizeof(word_t)) + FR_AA + fi->frame_size );

			user_iter_t *uiter = colm_uiter_create( prg, &sp, fi, search_id );
			vm_set_local(exec, field, (SW) uiter);

			/* This is a setup similar to as a call, only the frame structure
			 * is slightly different for user iterators. We aren't going to do
			 * the call. We don't need to set up the return ip because the
			 * uiter advance will set it. The frame and the frame id we need
			 * to do because they are set once for the lifetime of the
			 * iterator. */
			vm_push_type( tree_t**, exec->call_args );
			vm_push_type( long, exec->frame_id );  /* Return frame id. */

			vm_push_type( code_t*, 0 );            /* Return instruction pointer,  */
			vm_push_type( tree_t**, exec->iframe_ptr ); /* Return iframe. */
			vm_push_type( tree_t**, exec->frame_ptr );  /* Return frame. */

			uiter->frame = vm_ptop();
			vm_pushn( fi->frame_size );
			memset( vm_ptop(), 0, sizeof(word_t) * fi->frame_size );

			uiter_init( prg, sp, uiter, fi, true );
			break;
		}
		case IN_UITER_CREATE_WC: {
			short field;
			half_t func_id, search_id;
			read_half( field );
			read_half( func_id );
			read_half( search_id );

			debug( prg, REALM_BYTECODE, "IN_UITER_CREATE_WC\n" );

			struct function_info *fi = prg->rtd->function_info + func_id;

			vm_contiguous( (sizeof(user_iter_t) / sizeof(word_t)) + FR_AA + fi->frame_size );

			user_iter_t *uiter = colm_uiter_create( prg, &sp, fi, search_id );
			vm_set_local(exec, field, (SW) uiter);

			/* This is a setup similar to as a call, only the frame structure
			 * is slightly different for user iterators. We aren't going to do
			 * the call. We don't need to set up the return ip because the
			 * uiter advance will set it. The frame and the frame id we need
			 * to do because they are set once for the lifetime of the
			 * iterator. */
			vm_push_type( tree_t**, exec->call_args );
			vm_push_type( long, exec->frame_id );  /* Return frame id. */

			vm_push_type( code_t*, 0 );            /* Return instruction pointer,  */
			vm_push_type( tree_t**, exec->iframe_ptr ); /* Return iframe. */
			vm_push_type( tree_t**, exec->frame_ptr );  /* Return frame. */

			uiter->frame = vm_ptop();
			vm_pushn( fi->frame_size );
			memset( vm_ptop(), 0, sizeof(word_t) * fi->frame_size );

			uiter_init( prg, sp, uiter, fi, false );
			break;
		}
		case IN_UITER_DESTROY:
		case IN_UITER_UNWIND: {
			short field;
			read_half( field );

			debug( prg, REALM_BYTECODE, "IN_UITER_DESTROY/IN_UITER_UNWIND %hd\n", field );

			/* The loop ended, or a break, a return or an exit left it. The
			 * loop's code pops the iterator's arguments after this.
			 * uiter_teardown pops the iterator off the stack, so clear its
			 * local. */
			user_iter_t *uiter = (user_iter_t*) vm_get_local(exec, field);
			uiter_teardown( prg, exec, &sp, uiter );
			vm_set_local( exec, field, 0 );
			break;
		}

		case IN_RET: {
			struct frame_info *fi = &prg->rtd->frame_info[exec->frame_id];
			release_locals( prg, sp, exec->frame_ptr, fi );
			vm_popn( fi->frame_size );

			exec->frame_id = vm_pop_type(long);
			exec->frame_ptr = vm_pop_type(tree_t**);
			instr = vm_pop_type(code_t*);
			exec->ret_val = vm_pop_tree();
			vm_pop_value();
			//vm_popn( fi->argSize );

			fi = &prg->rtd->frame_info[exec->frame_id];
			debug( prg, REALM_BYTECODE, "IN_RET %s\n", fi->name );

			/* This if for direct calls of functions. */
			if ( instr == 0 ){
				//assert( sp == root );
				return sp;
			}

			/* Might be some unwind code. */
			instr = skip_unwind( instr );
				
			break;
		}
		case IN_TO_UPPER: {
			debug( prg, REALM_BYTECODE, "IN_TO_UPPER\n" );

			tree_t *in = vm_pop_tree();
			if ( in == 0 )
				runtime_error( prg, "toupper of a nil str" );
			head_t *head = string_to_upper( in->tokdata );
			tree_t *upper = construct_string( prg, head );
			colm_tree_upref( prg, upper );
			vm_push_tree( upper );
			colm_tree_downref( prg, sp, in );
			break;
		}
		case IN_TO_LOWER: {
			debug( prg, REALM_BYTECODE, "IN_TO_LOWER\n" );

			tree_t *in = vm_pop_tree();
			if ( in == 0 )
				runtime_error( prg, "tolower of a nil str" );
			head_t *head = string_to_lower( in->tokdata );
			tree_t *lower = construct_string( prg, head );
			colm_tree_upref( prg, lower );
			vm_push_tree( lower );
			colm_tree_downref( prg, sp, in );
			break;
		}
		case IN_OPEN_FILE: {
			debug( prg, REALM_BYTECODE, "IN_OPEN_FILE\n" );

			tree_t *mode = vm_pop_tree();
			tree_t *name = vm_pop_tree();
			if ( name == 0 )
				runtime_error( prg, "open with a nil file name" );
			if ( mode == 0 )
				runtime_error( prg, "open with a nil mode" );
			stream_t *res = colm_stream_open_file( prg, name, mode );
			vm_push_stream( res );
			colm_tree_downref( prg, sp, name );
			colm_tree_downref( prg, sp, mode );
			break;
		}
		case IN_GET_CONST: {
			short constValId;
			read_half( constValId );

			switch ( constValId ) {
				case CONST_STDIN: {
					debug( prg, REALM_BYTECODE, "CONST_STDIN\n" );

					/* Pop the root object. */
					vm_pop_tree();

					make_stdin( prg );

					vm_push_stream( prg->stdin_val );
					break;
				}
				case CONST_STDOUT: {
					debug( prg, REALM_BYTECODE, "CONST_STDOUT\n" );

					/* Pop the root object. */
					vm_pop_tree();
					make_stdout( prg );

					vm_push_stream( prg->stdout_val );
					break;
				}
				case CONST_STDERR: {
					debug( prg, REALM_BYTECODE, "CONST_STDERR\n" );

					/* Pop the root object. */
					vm_pop_tree();

					make_stderr( prg );

					vm_push_stream( prg->stderr_val );
					break;
				}
				case CONST_ARG: {
					word_t offset;
					read_word( offset );

					debug( prg, REALM_BYTECODE, "CONST_ARG %d\n", offset );

					/* Pop the root object. */
					vm_pop_tree();

					head_t *lit = make_literal( prg, offset );
					tree_t *tree = construct_string( prg, lit );
					colm_tree_upref( prg, tree );
					vm_push_tree( tree );
					break;
				}
			}
			break;
		}
		case IN_SYSTEM: {
			debug( prg, REALM_BYTECODE, "IN_SYSTEM\n" );

			vm_pop_tree();
			str_t *cmd = vm_pop_string();
			if ( cmd == 0 )
				runtime_error( prg, "system with a nil command" );

			char *cmd0 = malloc( cmd->value->length + 1 );
			memcpy( cmd0, cmd->value->data, cmd->value->length );
			cmd0[cmd->value->length] = 0;

			int res = system( cmd0 );

			free( cmd0 );

#if defined(HAVE_SYS_WAIT_H)
			if ( WIFSIGNALED( res ) )
				raise( WTERMSIG( res ) );
			res = WEXITSTATUS( res );
#else
            // WARNING: Check result
#endif

			colm_tree_downref( prg, sp, (tree_t*)cmd );

			value_t val = res;
			vm_push_value( val );
			break;
		}

		case IN_DONE:
			return sp;

		case IN_FN: {
			c = *instr++;
			switch ( c ) {
			case FN_STR_ATOI: {
				debug( prg, REALM_BYTECODE, "FN_STR_ATOI\n" );

				str_t *str = vm_pop_string();
				if ( str == 0 )
					runtime_error( prg, "atoi of a nil str" );
				word_t res = str_atoi( str->value );
				value_t integer = res;
				vm_push_value( integer );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_STR_ATOO: {
				debug( prg, REALM_BYTECODE, "FN_STR_ATOO\n" );

				str_t *str = vm_pop_string();
				if ( str == 0 )
					runtime_error( prg, "atoo of a nil str" );
				word_t res = str_atoo( str->value );
				value_t integer = res;
				vm_push_value( integer );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_STR_UORD8: {
				debug( prg, REALM_BYTECODE, "FN_STR_UORD8\n" );

				str_t *str = vm_pop_string();
				if ( str == 0 )
					runtime_error( prg, "uord8 of a nil str" );
				word_t res = str_uord8( str->value );
				value_t integer = res;
				vm_push_value( integer );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_STR_UORD16: {
				debug( prg, REALM_BYTECODE, "FN_STR_UORD16\n" );

				str_t *str = vm_pop_string();
				if ( str == 0 )
					runtime_error( prg, "uord16 of a nil str" );
				word_t res = str_uord16( str->value );
				value_t integer = res;
				vm_push_value( integer );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_STR_PREFIX: {
				debug( prg, REALM_BYTECODE, "FN_STR_PREFIX\n" );

				str_t *str = vm_pop_string();
				value_t len = vm_pop_value();
				if ( str == 0 )
					runtime_error( prg, "prefix of a nil str" );

				str_t *res = string_prefix( prg, str, (long) len );
				colm_tree_upref( prg, (tree_t*) res );
				vm_push_string( res );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_STR_SUFFIX: {
				debug( prg, REALM_BYTECODE, "FN_STR_SUFFIX\n" );

				str_t *str = vm_pop_string();
				value_t pos = vm_pop_value();
				if ( str == 0 )
					runtime_error( prg, "suffix of a nil str" );

				str_t *res = string_suffix( prg, str, (long) pos );
				colm_tree_upref( prg, (tree_t*) res );
				vm_push_string( res );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_PREFIX: {
				debug( prg, REALM_BYTECODE, "FN_PREFIX\n" );

				value_t len = vm_pop_value();
				str_t *str = vm_pop_string();
				if ( str == 0 )
					runtime_error( prg, "prefix of a nil str" );

				str_t *res = string_prefix( prg, str, (long) len );
				colm_tree_upref( prg, (tree_t*) res );
				vm_push_string( res );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_SUFFIX: {
				debug( prg, REALM_BYTECODE, "FN_SUFFIX\n" );

				value_t pos = vm_pop_value();
				str_t *str = vm_pop_string();
				if ( str == 0 )
					runtime_error( prg, "suffix of a nil str" );

				str_t *res = string_suffix( prg, str, (long) pos );
				colm_tree_upref( prg, (tree_t*) res );
				vm_push_string( res );
				colm_tree_downref( prg, sp, (tree_t*)str );
				break;
			}
			case FN_SPRINTF: {
				debug( prg, REALM_BYTECODE, "FN_SPRINTF\n" );

				vm_pop_tree();
				value_t integer = vm_pop_value();
				str_t *format = vm_pop_string();
				if ( format == 0 )
					runtime_error( prg, "sprintf with a nil format" );
				head_t *res = string_sprintf( prg, format, (long)integer );
				str_t *str = (str_t*)construct_string( prg, res );
				colm_tree_upref( prg, (tree_t*)str );
				vm_push_string( str );
				colm_tree_downref( prg, sp, (tree_t*)format );
				break;
			}
			case FN_LOAD_ARG0: {
				half_t field;
				read_half( field );
				debug( prg, REALM_BYTECODE, "FN_LOAD_ARG0 %lu\n", field );

				/* tree_t comes back upreffed. */
				tree_t *tree = construct_arg0( prg, prg->argc, prg->argv, prg->argl );
				tree_t *prev = colm_struct_get_field( prg->global, tree_t*, field );
				colm_tree_downref( prg, sp, prev );
				colm_struct_set_field( prg->global, tree_t*, field, tree );
				break;
			}
			case FN_LOAD_ARGV: {
				half_t field;
				read_half( field );
				debug( prg, REALM_BYTECODE, "FN_LOAD_ARGV %lu\n", field );

				list_t *list = construct_argv( prg, prg->argc, prg->argv, prg->argl );
				colm_struct_set_field( prg->global, list_t*, field, list );
				break;
			}
			case FN_INIT_STDS: {
				half_t field;
				read_half( field );
				debug( prg, REALM_BYTECODE, "FN_INIT_STDS %lu\n", field );

				list_t *list = construct_stds( prg );
				colm_struct_set_field( prg->global, list_t*, field, list );
				break;
			}
			case FN_STOP: {
				debug( prg, REALM_BYTECODE, "FN_STOP\n" );

				flush_streams( prg );
				goto out;
			}


			/* A weak reference's slot keeps a cell (weak-reference-design.md).
			 * None of these counts the struct it pushes or releases the one
			 * it pops: nothing on the VM stack is counted until #668's
			 * instructions are. */
			case FN_GET_LOCAL_WEAK_R: {
				short field;
				read_half( field );

				debug( prg, REALM_BYTECODE, "FN_GET_LOCAL_WEAK_R %hd\n", field );

				struct colm_weak *weak =
						(struct colm_weak*)vm_get_local( exec, field );
				vm_push_struct( colm_weak_get( weak ) );
				break;
			}
			case FN_SET_LOCAL_WEAK_WC: {
				short field;
				read_half( field );

				debug( prg, REALM_BYTECODE, "FN_SET_LOCAL_WEAK_WC %hd\n", field );

				struct_t *target = vm_pop_struct();
				struct colm_weak **slot =
						(struct colm_weak**)vm_get_plocal( exec, field );
				colm_weak_set( prg, slot, target );
				break;
			}
			case FN_GET_STRUCT_WEAK_R: {
				short field;
				read_half( field );

				debug( prg, REALM_BYTECODE, "FN_GET_STRUCT_WEAK_R %hd\n", field );

				struct_t *obj = vm_pop_struct();
				if ( obj == 0 )
					runtime_error( prg, "reading a field of a nil struct" );
				struct colm_weak *weak = colm_struct_get_field( obj,
						struct colm_weak*, field );
				vm_push_struct( colm_weak_get( weak ) );
				break;
			}
			case FN_SET_STRUCT_WEAK_WC: {
				short field;
				read_half( field );

				debug( prg, REALM_BYTECODE, "FN_SET_STRUCT_WEAK_WC %hd\n", field );

				struct_t *obj = vm_pop_struct();
				struct_t *target = vm_pop_struct();
				if ( obj == 0 )
					runtime_error( prg, "setting a field of a nil struct" );
				colm_weak_set( prg, colm_struct_get_addr( obj,
						struct colm_weak**, field ), target );
				break;
			}
			case FN_SET_STRUCT_WEAK_WV: {
				short field;
				read_half( field );

				debug( prg, REALM_BYTECODE, "FN_SET_STRUCT_WEAK_WV %hd\n", field );

				struct_t *obj = vm_pop_struct();
				struct_t *target = vm_pop_struct();
				if ( obj == 0 )
					runtime_error( prg, "setting a field of a nil struct" );

				/* The field gets a new cell. The old one goes to the reverse
				 * code, still on its target's list. */
				struct colm_weak *prev = colm_struct_get_field( obj,
						struct colm_weak*, field );
				colm_struct_set_field( obj, struct colm_weak*, field,
						colm_weak_new( prg, target ) );

				rcode_code( exec, IN_FN );
				rcode_code( exec, FN_SET_STRUCT_WEAK_BKT );
				rcode_half( exec, field );
				rcode_word( exec, (word_t)prev );
				rcode_unit_term( exec );
				break;
			}
			case FN_SET_STRUCT_WEAK_BKT: {
				short field;
				word_t wprev;
				read_half( field );
				read_word( wprev );

				debug( prg, REALM_BYTECODE, "FN_SET_STRUCT_WEAK_BKT %hd\n", field );

				/* The old cell goes back. It reads nil if its target was freed
				 * since. */
				struct_t *obj = vm_pop_struct();
				struct colm_weak *cur = colm_struct_get_field( obj,
						struct colm_weak*, field );
				colm_struct_set_field( obj, struct colm_weak*, field,
						(struct colm_weak*)wprev );
				colm_weak_free( prg, cur );
				break;
			}
			case FN_GET_FIELD_WEAK_R: {
				short field;
				half_t obj_id;
				read_half( field );
				read_half( obj_id );

				debug( prg, REALM_BYTECODE, "FN_GET_FIELD_WEAK_R %d\n", field );

				tree_t *obj = vm_pop_tree();
				if ( obj == 0 )
					runtime_error( prg, "reading an attribute of a nil tree" );
				check_attr_type( prg, obj, obj_id,
						"reading an attribute of a tree of another type" );
				colm_tree_downref( prg, sp, obj );

				/* A pointer tree with AF_WEAK_PTR holds a cell. One that
				 * make_token made holds the struct itself. */
				tree_t *pointer = colm_tree_get_field( obj, field );
				struct_t *target = 0;
				if ( pointer != 0 ) {
					value_t value = colm_get_pointer_val( pointer );
					if ( pointer->flags & AF_WEAK_PTR )
						target = colm_weak_get( (struct colm_weak*)value );
					else
						target = (struct_t*)value;
				}
				vm_push_struct( target );
				break;
			}
			case FN_SET_FIELD_WEAK_WC:
			case FN_SET_FIELD_WEAK_WV: {
				int revert = c == FN_SET_FIELD_WEAK_WV;
				short field;
				half_t obj_id;
				read_half( field );
				read_half( obj_id );

				debug( prg, REALM_BYTECODE, "FN_SET_FIELD_WEAK %d %d\n",
						revert, field );

				tree_t *obj = vm_pop_tree();
				struct_t *target = vm_pop_struct();
				if ( obj == 0 )
					runtime_error( prg, "setting an attribute of a nil tree" );
				check_attr_type( prg, obj, obj_id,
						"setting an attribute of a tree of another type" );
				colm_tree_downref( prg, sp, obj );

				tree_t *pointer = colm_construct_weak_pointer( prg, target );
				colm_tree_upref( prg, pointer );

				tree_t *prev = colm_tree_get_field( obj, field );
				colm_tree_set_field( prg, obj, field, pointer );

				if ( revert ) {
					/* As in IN_SET_FIELD_VAL_WV: the old pointer tree goes to
					 * the reverse code, and its cell with it. */
					rcode_code( exec, IN_SET_FIELD_TREE_BKT );
					rcode_half( exec, field );
					rcode_word( exec, (word_t)prev );
					rcode_unit_term( exec );
				}
				else {
					colm_tree_downref( prg, sp, prev );
				}
				break;
			}
			case FN_WEAK_TO_POINTER: {
				debug( prg, REALM_BYTECODE, "FN_WEAK_TO_POINTER\n" );

				/* As IN_VAL_TO_POINTER, for a weak attribute that a
				 * constructor sets. */
				struct_t *target = vm_pop_struct();
				tree_t *pointer = colm_construct_weak_pointer( prg, target );
				colm_tree_upref( prg, pointer );
				vm_push_tree( pointer );
				break;
			}
			case FN_STASH_ARG_WEAK: {
				half_t pos;
				read_half( pos );

				debug( prg, REALM_BYTECODE, "FN_STASH_ARG_WEAK %hd\n", pos );

				struct_t *target = vm_pop_struct();
				struct colm_weak *weak = colm_weak_new( prg, target );
				((value_t*)exec->call_args)[pos] = (value_t)weak;
				break;
			}
			case FN_SAVE_RET_WEAK: {
				debug( prg, REALM_BYTECODE, "FN_SAVE_RET_WEAK\n" );

				struct_t *target = vm_pop_struct();
				vm_set_local( exec, FR_RV, (tree_t*)colm_weak_new( prg, target ) );
				break;
			}
			case FN_LOAD_RETVAL_WEAK: {
				debug( prg, REALM_BYTECODE, "FN_LOAD_RETVAL_WEAK\n" );

				/* The callee's frame is gone by now, so a target that only
				 * its locals held is freed, and reads nil. */
				struct colm_weak *weak = (struct colm_weak*)exec->ret_val;
				exec->ret_val = 0;
				vm_push_struct( colm_weak_get( weak ) );
				colm_weak_free( prg, weak );
				break;
			}
			case FN_POP_WEAK: {
				debug( prg, REALM_BYTECODE, "FN_POP_WEAK\n" );

				/* A weak argument's cell, in the slots of a call never made. */
				struct colm_weak *weak = (struct colm_weak*)vm_pop_value();
				colm_weak_free( prg, weak );
				break;
			}

			case FN_VMAP_INSERT_WC: {
				debug_decl( short, gen_id );
				debug_read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VMAP_INSERT_WC %hd\n", gen_id );

				map_t *map = vm_pop_map();
				if ( map == 0 )
					runtime_error( prg, "insert into a nil map" );
				map_change_check( prg, map, 0 );
				struct_t *value = vm_pop_struct();
				struct_t *key = vm_pop_struct();

				/* As colm_vmap_insert(), but an element the map doesn't take,
				 * since it has the key, is freed at once. */
				struct generic_info *gi = map->generic_info;
				struct colm_struct *el = colm_struct_new_el( prg,
						gi->el_struct_id );
				key = (struct_t*)colm_value_put( prg, sp,
						gi->key_type, (value_t)key );
				value = (struct_t*)colm_value_put( prg, sp,
						gi->value_type, (value_t)value );
				colm_struct_set_field( el, struct_t*, gi->el_offset, key );
				colm_struct_set_field( el, struct_t*, 0, value );
				if ( colm_map_insert( prg, map, colm_struct_get_addr( el,
						map_el_t*, gi->el_offset ) ) == 0 )
					el_free( prg, sp, el );

				//colm_tree_upref( prg, prg->trueVal );
				vm_push_tree( prg->true_val );
				break;
			}
			case FN_VMAP_INSERT_WV: {
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VMAP_INSERT_WV %hd\n", gen_id );

				map_t *map = vm_pop_map();
				if ( map == 0 )
					runtime_error( prg, "insert into a nil map" );
				map_change_check( prg, map, 0 );
				struct_t *value = vm_pop_struct();
				struct_t *key = vm_pop_struct();

				/* As in FN_VMAP_INSERT_WC. */
				struct generic_info *gi = map->generic_info;
				struct colm_struct *el = colm_struct_new_el( prg,
						gi->el_struct_id );
				key = (struct_t*)colm_value_put( prg, sp,
						gi->key_type, (value_t)key );
				value = (struct_t*)colm_value_put( prg, sp,
						gi->value_type, (value_t)value );
				colm_struct_set_field( el, struct_t*, gi->el_offset, key );
				colm_struct_set_field( el, struct_t*, 0, value );
				map_el_t *inserted = colm_map_insert( prg, map,
						colm_struct_get_addr( el, map_el_t*, gi->el_offset ) );
				if ( inserted == 0 )
					el_free( prg, sp, el );

				//colm_tree_upref( prg, prg->trueVal );
				vm_push_tree( prg->true_val );

				rcode_code( exec, IN_FN );
				rcode_code( exec, FN_VMAP_INSERT_BKT );
				rcode_half( exec, gen_id );
				rcode_code( exec, inserted != 0 ? 1 : 0 );
				rcode_word( exec, (word_t)inserted );
				rcode_unit_term( exec );
				break;
			}
			case FN_VMAP_INSERT_BKT: {
				uchar inserted;
				word_t wmap_el;

				consume_half(); //( gen_id );
				read_byte( inserted );
				read_word( wmap_el );

				map_el_t *map_el = (map_el_t*)wmap_el;

				debug( prg, REALM_BYTECODE, "FN_VMAP_INSERT_BKT %d\n",
						(int)inserted );

				map_t *map = vm_pop_map();

				/* The element is in the map as the insert left it. Nothing
				 * else holds it once it is out. */
				if ( inserted ) {
					map_change_check( prg, map, 1 );
					colm_map_detach( prg, map, map_el );
					el_free( prg, sp, colm_generic_el_container( prg, map_el,
							map->generic_info - prg->rtd->generic_info ) );
				}
				break;
			}
			case FN_VMAP_REMOVE_WC: {
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VMAP_REMOVE_WC %hd\n", gen_id );

				map_t *map = vm_pop_map();
				if ( map == 0 )
					runtime_error( prg, "remove from a nil map" );
				map_change_check( prg, map, 0 );
				tree_t *key = vm_pop_tree();

				map_el_t *map_el = colm_vmap_remove( prg, map, key );

				/* The removed value, with a reference of its own, and the
				 * element goes. */
				value_t val = 0;
				if ( map_el != 0 ) {
					struct colm_struct *el = colm_generic_el_container( prg, map_el, gen_id );
					val = colm_struct_get_field( el, value_t, 0 );
					val = colm_value_get( prg,
							map->generic_info->value_type, val );
					el_free( prg, sp, el );
				}
				vm_push_value( val );

				colm_value_release( prg, sp,
						map->generic_info->key_type, (value_t)key );
				break;
			}
			case FN_VMAP_REMOVE_WV: {
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VMAP_REMOVE_WV %hd\n", gen_id );

				map_t *map = vm_pop_map();
				if ( map == 0 )
					runtime_error( prg, "remove from a nil map" );
				map_change_check( prg, map, 0 );
				tree_t *key = vm_pop_tree();

				map_el_t *map_el = colm_vmap_remove( prg, map, key );

				/* The removed value, as in FN_VMAP_REMOVE_WC. The reverse code
				 * holds the element now. */
				value_t val = 0;
				if ( map_el != 0 ) {
					struct colm_struct *el = colm_generic_el_container( prg, map_el, gen_id );
					val = colm_struct_get_field( el, value_t, 0 );
					val = colm_value_get( prg,
							map->generic_info->value_type, val );
				}
				vm_push_value( val );

				colm_value_release( prg, sp,
						map->generic_info->key_type, (value_t)key );

				/* Reverse instruction. Puts back the element, if one was
				 * removed. */
				rcode_code( exec, IN_FN );
				rcode_code( exec, FN_VMAP_REMOVE_BKT );
				rcode_half( exec, gen_id );
				rcode_word( exec, (word_t)map_el );
				rcode_unit_term( exec );
				break;
			}
			case FN_VMAP_REMOVE_BKT: {
				word_t wmap_el;

				consume_half(); //( gen_id );
				read_word( wmap_el );

				map_el_t *map_el = (map_el_t*)wmap_el;

				debug( prg, REALM_BYTECODE, "FN_VMAP_REMOVE_BKT %d\n",
						map_el != 0 ? 1 : 0 );

				map_t *map = vm_pop_map();

				/* The map doesn't have the key: it is as the remove left it. */
				if ( map_el != 0 ) {
					map_change_check( prg, map, 1 );
					colm_map_insert( prg, map, map_el );
				}
				break;
			}
			case FN_VMAP_CONTAINS: {
				debug_decl( short, gen_id );
				debug_read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VMAP_CONTAINS %hd\n", gen_id );

				map_t *map = vm_pop_map();
				if ( map == 0 )
					runtime_error( prg, "contains on a nil map" );
				tree_t *key = vm_pop_tree();

				map_el_t *map_el = colm_map_find( prg, map, key );
				vm_push_tree( map_el != 0 ? prg->true_val : prg->false_val );

				colm_value_release( prg, sp,
						map->generic_info->key_type, (value_t)key );
				break;
			}
			case FN_VMAP_SET_WC:
			case FN_VMAP_SET_WV: {
				/* Inserts the key with the value, or gives the key the value
				 * if the map has it already, in one lookup. */
				int revert = c == FN_VMAP_SET_WV;
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VMAP_SET %d %hd\n", revert, gen_id );

				map_t *map = vm_pop_map();
				if ( map == 0 )
					runtime_error( prg, "set in a nil map" );
				map_change_check( prg, map, 0 );
				struct_t *value = vm_pop_struct();
				struct_t *key = vm_pop_struct();

				struct generic_info *gi = map->generic_info;
				struct colm_struct *el = colm_struct_new_el( prg,
						gi->el_struct_id );
				key = (struct_t*)colm_value_put( prg, sp,
						gi->key_type, (value_t)key );
				value = (struct_t*)colm_value_put( prg, sp,
						gi->value_type, (value_t)value );
				colm_struct_set_field( el, struct_t*, gi->el_offset, key );
				colm_struct_set_field( el, struct_t*, 0, value );

				map_el_t *found = 0;
				map_el_t *inserted = map_insert_el( prg, map,
						colm_struct_get_addr( el, map_el_t*, gi->el_offset ), &found );

				value_t old = 0;
				if ( inserted == 0 ) {
					/* The map has the key. Its element takes the value, and the
					 * new one, which nothing else saw, goes with its key. */
					struct colm_struct *fel = colm_generic_el_container( prg, found, gen_id );
					old = colm_struct_get_field( fel, value_t, 0 );
					colm_struct_set_field( fel, value_t, 0, (value_t)value );
					colm_struct_set_field( el, value_t, 0, 0 );
					el_free( prg, sp, el );

					/* Reverting, the old value's reference goes into the
					 * reverse code. */
					if ( !revert )
						colm_value_release( prg, sp, gi->value_type, old );
				}

				vm_push_tree( inserted != 0 ? prg->true_val : prg->false_val );

				if ( revert ) {
					/* Reverse code. The element it added, or the one whose value
					 * it replaced, with the old value. */
					rcode_code( exec, IN_FN );
					rcode_code( exec, FN_VMAP_SET_BKT );
					rcode_half( exec, gen_id );
					rcode_code( exec, inserted != 0 ? 1 : 0 );
					rcode_word( exec, (word_t)( inserted != 0 ? inserted : found ) );
					rcode_word( exec, (word_t)old );
					rcode_unit_term( exec );
				}
				break;
			}
			case FN_VMAP_SET_BKT: {
				short gen_id;
				uchar inserted;
				word_t wmap_el, wold;
				read_half( gen_id );
				read_byte( inserted );
				read_word( wmap_el );
				read_word( wold );

				debug( prg, REALM_BYTECODE, "FN_VMAP_SET_BKT %d\n", (int)inserted );

				map_t *map = vm_pop_map();
				map_change_check( prg, map, 1 );
				map_el_t *map_el = (map_el_t*)wmap_el;

				/* The element is in the map as the set left it. One it added
				 * goes. */
				if ( inserted ) {
					colm_map_detach( prg, map, map_el );
					el_free( prg, sp, colm_generic_el_container( prg, map_el, gen_id ) );
				}
				else {
					struct colm_struct *el = colm_generic_el_container( prg, map_el, gen_id );
					value_t cur = colm_struct_get_field( el, value_t, 0 );
					colm_struct_set_field( el, value_t, 0, (value_t)wold );
					colm_value_release( prg, sp,
							map->generic_info->value_type, cur );
				}
				break;
			}
			case FN_VMAP_FIND: {
				debug_decl( short, gen_id );
				debug_read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VMAP_FIND %hd\n", gen_id );

				map_t *map = vm_pop_map();
				if ( map == 0 )
					runtime_error( prg, "find in a nil map" );
				tree_t *key = vm_pop_tree();

				tree_t *result = colm_vmap_find( prg, map, key );
	
				vm_push_tree( result );

				colm_value_release( prg, sp,
						map->generic_info->key_type, (value_t)key );
				break;
			}
			case FN_VLIST_PUSH_TAIL_WC: {
				debug_decl( short, gen_id );
				debug_read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_PUSH_TAIL_WC %hd\n", gen_id );

				list_t *list = vm_pop_list();
				if ( list == 0 )
					runtime_error( prg, "push to a nil list" );
				list_change_check( prg, list, 0 );
				value_t value = vm_pop_value();
				value = colm_value_put( prg, sp,
						list->generic_info->value_type, value );

				colm_vlist_append( prg, list, value );

				vm_push_tree( prg->true_val );
				break;
			}
			case FN_VLIST_PUSH_TAIL_WV: {
				debug_decl( short, gen_id );
				debug_read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_PUSH_TAIL_WV %hd\n", gen_id );

				list_t *list = vm_pop_list();
				if ( list == 0 )
					runtime_error( prg, "push to a nil list" );
				list_change_check( prg, list, 0 );
				value_t value = vm_pop_value();
				value = colm_value_put( prg, sp,
						list->generic_info->value_type, value );

				colm_vlist_append( prg, list, value );

				vm_push_tree( prg->true_val );

				/* Set up reverse code. Needs no args. */
				rcode_code( exec, IN_FN );
				rcode_code( exec, FN_VLIST_PUSH_TAIL_BKT );
				rcode_unit_term( exec );
				break;
			}
			case FN_VLIST_PUSH_TAIL_BKT: {
				debug( prg, REALM_BYTECODE, "FN_VLIST_PUSH_TAIL_BKT\n" );

				/* The pushed value is at that end: the list is as the push
				 * left it. Its element goes. */
				list_t *list = vm_pop_list();
				list_change_check( prg, list, 1 );
				list_el_t *list_el = colm_list_detach_tail( list );
				el_free( prg, sp, colm_generic_el_container( prg, list_el,
						list->generic_info - prg->rtd->generic_info ) );
				break;
			}
			case FN_VLIST_PUSH_HEAD_WC: {
				debug_decl( short, gen_id );
				debug_read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_PUSH_HEAD_WC %hd\n", gen_id );

				list_t *list = vm_pop_list();
				if ( list == 0 )
					runtime_error( prg, "push to a nil list" );
				list_change_check( prg, list, 0 );
				value_t value = vm_pop_value();
				value = colm_value_put( prg, sp,
						list->generic_info->value_type, value );

				colm_vlist_prepend( prg, list, value );

				vm_push_tree( prg->true_val );
				break;
			}
			case FN_VLIST_PUSH_HEAD_WV: {
				debug_decl( short, gen_id );
				debug_read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_PUSH_HEAD_WV %hd\n", gen_id );

				list_t *list = vm_pop_list();
				if ( list == 0 )
					runtime_error( prg, "push to a nil list" );
				list_change_check( prg, list, 0 );
				value_t value = vm_pop_value();
				value = colm_value_put( prg, sp,
						list->generic_info->value_type, value );

				colm_vlist_prepend( prg, list, value );

				vm_push_tree( prg->true_val );

				/* Set up reverse code. Needs no args. */
				rcode_code( exec, IN_FN );
				rcode_code( exec, FN_VLIST_PUSH_HEAD_BKT );
				rcode_unit_term( exec );
				break;
			}
			case FN_VLIST_PUSH_HEAD_BKT: {
				debug( prg, REALM_BYTECODE, "FN_VLIST_PUSH_HEAD_BKT\n" );

				/* The pushed value is at that end: the list is as the push
				 * left it. Its element goes. */
				list_t *list = vm_pop_list();
				list_change_check( prg, list, 1 );
				list_el_t *list_el = colm_list_detach_head( list );
				el_free( prg, sp, colm_generic_el_container( prg, list_el,
						list->generic_info - prg->rtd->generic_info ) );
				break;
			}
			case FN_VLIST_POP_HEAD_WC: {
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_HEAD_WC %hd\n", gen_id );

				list_t *list = vm_pop_list();
				pop_check( prg, list );
				list_change_check( prg, list, 0 );

				/* The value comes off with a reference of its own, and the
				 * element goes. */
				list_el_t *list_el = list->head;
				value_t result = colm_vlist_detach_head( prg, list );
				el_free( prg, sp, colm_generic_el_container( prg, list_el, gen_id ) );
				vm_push_value( result );
				break;
			}
			case FN_VLIST_POP_HEAD_WV: {
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_HEAD_WV %hd\n", gen_id );

				list_t *list = vm_pop_list();
				pop_check( prg, list );
				list_change_check( prg, list, 0 );

				/* As in the _WC form, but the reverse code holds the element,
				 * with its own reference to the value. */
				list_el_t *list_el = list->head;
				value_t result = colm_vlist_detach_head( prg, list );
				struct colm_struct *el = colm_generic_el_container( prg, list_el, gen_id );
				vm_push_value( result );

				/* Set up reverse. */
				rcode_code( exec, IN_FN );
				rcode_code( exec, FN_VLIST_POP_HEAD_BKT );
				rcode_half( exec, gen_id );
				rcode_word( exec, (word_t)el );
				rcode_unit_term( exec );
				break;
			}
			case FN_VLIST_POP_HEAD_BKT: {
				word_t wel;
				consume_half(); //( gen_id );
				read_word( wel );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_HEAD_BKT\n" );

				list_t *list = vm_pop_list();
				list_change_check( prg, list, 1 );

				/* The element the pop took off goes back, with its value. */
				struct colm_struct *el = (struct colm_struct*)wel;
				colm_list_prepend( list, colm_struct_get_addr( el, list_el_t*,
						list->generic_info->el_offset ) );
				break;
			}
			case FN_VLIST_POP_TAIL_WC: {
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_TAIL_WC %hd\n", gen_id );

				list_t *list = vm_pop_list();
				pop_check( prg, list );
				list_change_check( prg, list, 0 );

				/* The value comes off with a reference of its own, and the
				 * element goes. */
				list_el_t *list_el = list->tail;
				value_t result = colm_vlist_detach_tail( prg, list );
				el_free( prg, sp, colm_generic_el_container( prg, list_el, gen_id ) );
				vm_push_value( result );
				break;
			}
			case FN_VLIST_POP_TAIL_WV: {
				short gen_id;
				read_half( gen_id );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_TAIL_WV %hd\n", gen_id );

				list_t *list = vm_pop_list();
				pop_check( prg, list );
				list_change_check( prg, list, 0 );

				/* As in the _WC form, but the reverse code holds the element,
				 * with its own reference to the value. */
				list_el_t *list_el = list->tail;
				value_t result = colm_vlist_detach_tail( prg, list );
				struct colm_struct *el = colm_generic_el_container( prg, list_el, gen_id );
				vm_push_value( result );

				/* Set up reverse. */
				rcode_code( exec, IN_FN );
				rcode_code( exec, FN_VLIST_POP_TAIL_BKT );
				rcode_half( exec, gen_id );
				rcode_word( exec, (word_t)el );
				rcode_unit_term( exec );
				break;
			}
			case FN_VLIST_POP_TAIL_BKT: {
				word_t wel;
				consume_half(); //( gen_id );
				read_word( wel );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_TAIL_BKT\n" );

				list_t *list = vm_pop_list();
				list_change_check( prg, list, 1 );

				/* The element the pop took off goes back, with its value. */
				struct colm_struct *el = (struct colm_struct*)wel;
				colm_list_append( list, colm_struct_get_addr( el, list_el_t*,
						list->generic_info->el_offset ) );
				break;
			}

			case FN_EXIT_HARD: {
				debug( prg, REALM_BYTECODE, "FN_EXIT\n" );

				vm_pop_tree();
				prg->exit_status = vm_pop_type(long);
				prg->induce_exit = 1;
				exit_now( prg );
			}
			case FN_EXIT: {
				/* The unwind code follows the exit call (exception, see
				 * synthesis). */
				short unwind_len;
				read_half( unwind_len );

				debug( prg, REALM_BYTECODE, "FN_EXIT, unwind len: %hd\n", unwind_len );

				vm_pop_tree();
				prg->exit_status = vm_pop_type(long);
				prg->induce_exit = 1;

				/* Below an exported function that the host called is the
				 * pseudo call colm_run_func made, not the root frame the
				 * unwind stops at, so the unwind can't get back to the host.
				 * End the process instead, as exit_hard does, once what the
				 * program printed is out. */
				if ( exec->export_call )
					exit_now( prg );

				while ( true ) {
					/* In a user iterator's own code. Leave the iterator
					 * suspended here, as at a yield, and go on in the frame
					 * of the loop over it, whose unwind code ends it. */
					if ( exec->iframe_ptr != 0 && exec->frame_ptr == exec->iframe_ptr ) {
						user_iter_t *uiter = (user_iter_t*) vm_plocal_iframe( IFR_AA );
						uiter->yield_size = vm_ssize() - uiter->root_size;
						uiter->resume = instr - SIZEOF_HALF;
						uiter->frame = exec->frame_ptr;

						instr = (code_t*) vm_local_iframe(IFR_RIN);
						exec->frame_ptr = (tree_t**) vm_local_iframe(IFR_RFR);
						exec->iframe_ptr = (tree_t**) vm_local_iframe(IFR_RIF);

						read_half( unwind_len );
						continue;
					}

					/* The root: end its loops, then stop, leaving the
					 * pseudo-call setup and the locals to colm_execute. */
					if ( exec->frame_id == prg->rtd->root_frame_id ) {
						if ( unwind_len > 0 )
							sp = colm_execute_code( prg, exec, sp, instr );
						break;
					}

					struct frame_info *fi = &prg->rtd->frame_info[exec->frame_id];

					debug( prg, REALM_BYTECODE, "FN_EXIT, popping frame %s, "
							"unwind-len %hd, arg-size %ld\n",
							( fi->name != 0 ? fi->name : "<no-name>" ),
							unwind_len, fi->arg_size );

					if ( unwind_len > 0 )
						sp = colm_execute_code( prg, exec, sp, instr );

					/* Only functions have commit code. A frame without is a
					 * parser action's, which pcr_call pushed. */
					int action = fi->codeWC == 0;

					if ( action ) {
						/* Drop any reverse code unit the action began and
						 * didn't finish. The parser makes reverse code from
						 * whole units only. */
						exec->parser->pda_run->rcode_collect.tab_len -=
								exec->rcode_unit_len;
						exec->rcode_unit_len = 0;
					}

					release_locals( prg, sp, exec->frame_ptr, fi );

					if ( action ) {
						vm_popn( fi->frame_size );

						/* Back to the IN_PARSE_FRAG_W that called the
						 * action, which left the parser on the stack. */
						instr = pcr_return( prg, exec, &sp );
						parser_t *parser = vm_pop_parser();

						/* Let the parser finish up after the action. Seeing
						 * induce_exit, it stops without running another. */
						exec->pcr = colm_parse_frag( prg, sp,
								parser->pda_run, parser->input,
								exec->pcr );
						assert( exec->pcr == PCR_DONE );

						/* The parse site's unwind code follows the
						 * instruction. */
						instr += SIZEOF_CODE;
					}
					else {
						instr = pop_call_frame( prg, exec, &sp, fi );
					}

					read_half( unwind_len );
				}

				goto out;
			}
			default: {
				fatal( "UNKNOWN FUNCTION: 0x%02x -- something is wrong\n", c );
				break;
			}}
			break;
		}

		/* Halt is a default instruction given by the compiler when it is
		 * asked to generate and instruction it doesn't have. It is deliberate
		 * and can represent "not implemented" or "compiler error" because a
		 * variable holding instructions was not properly initialize. */
		case IN_HALT: {
			fatal( "IN_HALT -- compiler did something wrong\n" );
			exit(1);
			break;
		}
		default: {
			fatal( "UNKNOWN INSTRUCTION: 0x%02x -- something is wrong\n", *(instr-1) );
			assert(false);
			break;
		}
	}
	goto again;

out:
	if ( ! prg->induce_exit )
		assert( sp == root );
	return sp;
}

/*
 * Deleteing rcode required downreffing any trees held by it.
 */
static void rcode_downref( program_t *prg, tree_t **sp, code_t *instr )
{
again:
	switch ( *instr++ ) {
		case IN_PARSE_INIT_BKT: {
			debug( prg, REALM_BYTECODE, "IN_PARSE_INIT_BKT\n" );

			consume_word(); //( parser );
			consume_word(); //( steps );
			consume_word(); //( low );

			break;
		}
		case IN_SEND_EOF_BKT: {
			debug( prg, REALM_BYTECODE, "IN_SEND_EOF_BKT\n" );
			consume_word(); //( parser );
			break;
		}

		case IN_LOAD_TREE: {
			tree_t *w;
			read_tree( w );
			debug( prg, REALM_BYTECODE, "IN_LOAD_TREE %p\n", w );
			colm_tree_downref( prg, sp, w );
			break;
		}
		case IN_LOAD_WORD: {
			consume_word();
			debug( prg, REALM_BYTECODE, "IN_LOAD_WORD\n" );
			break;
		}
		case IN_RESTORE_LHS: {
			tree_t *restore;
			read_tree( restore );
			debug( prg, REALM_BYTECODE, "IN_RESTORE_LHS\n" );
			colm_tree_downref( prg, sp, restore );
			break;
		}

		case IN_PARSE_FRAG_BKT: {
			debug( prg, REALM_BYTECODE, "IN_PARSE_FRAG_BKT\n" );
			break;
		}
		case IN_PCR_RET: {
			debug( prg, REALM_BYTECODE, "IN_PCR_RET\n" );
			return;
		}
		case IN_PCR_END_DECK: {
			debug( prg, REALM_BYTECODE, "IN_PCR_END_DECK\n" );
			return;
		}
		case IN_SEND_TEXT_BKT: {
			tree_t *input;

			consume_word(); //( parser );
			read_tree( input );
			consume_word(); //( len );

			debug( prg, REALM_BYTECODE, "IN_SEND_TEXT_BKT\n" ); 

			colm_tree_downref( prg, sp, input );
			break;
		}
		case IN_SEND_TREE_BKT: {
			tree_t *input;

			consume_word(); //( parser );
			read_tree( input );
			consume_word(); //( len );

			debug( prg, REALM_BYTECODE, "IN_SEND_TREE_BKT\n" ); 

			colm_tree_downref( prg, sp, input );
			break;
		}
		case IN_SEND_STREAM_BKT: {
			consume_word(); //( sptr );
			consume_word(); //( input );
			consume_word(); //( len );

			debug( prg, REALM_BYTECODE, "IN_SEND_STREAM_BKT\n" );
			break;
		}

		case IN_INPUT_PULL_BKT: {
			tree_t *string;
			read_tree( string );

			debug( prg, REALM_BYTECODE, "IN_INPUT_PULL_BKT\n" );

			colm_tree_downref( prg, sp, string );
			break;
		}
		case IN_STREAM_PULL_BKT: {
			tree_t *string;
			read_tree( string );

			debug( prg, REALM_BYTECODE, "IN_STREAM_PULL_BKT\n" );

			colm_tree_downref( prg, sp, string );
			break;
		}
		case IN_INPUT_PUSH_BKT: {
			consume_word(); //( len );

			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_BKT\n" );
			break;
		}
		case IN_INPUT_PUSH_STREAM_BKT: {
			debug( prg, REALM_BYTECODE, "IN_INPUT_PUSH_STREAM_BKT\n" );
			break;
		}
		case IN_LOAD_GLOBAL_BKT: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_GLOBAL_BKT\n" );
			break;
		}
		case IN_LOAD_CONTEXT_BKT: {
			debug( prg, REALM_BYTECODE, "IN_LOAD_CONTEXT_BKT\n" );
			break;
		}
		case IN_LOAD_INPUT_BKT: {
			consume_word(); //( input );
			debug( prg, REALM_BYTECODE, "IN_LOAD_INPUT_BKT\n" );
			break;
		}
		case IN_GET_FIELD_TREE_BKT: {
			debug_decl( short, field );
			debug_read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_FIELD_TREE_BKT %hd\n", field );
			break;
		}
		case IN_SET_FIELD_TREE_BKT: {
			debug_decl( short, field );
			tree_t *val;
			debug_read_half( field );
			read_tree( val );

			debug( prg, REALM_BYTECODE, "IN_SET_FIELD_TREE_BKT %hd\n", field );

			colm_tree_downref( prg, sp, val );
			break;
		}
		case IN_GET_STRUCT_BKT: {
			debug_decl( short, field );
			debug_read_half( field );

			debug( prg, REALM_BYTECODE, "IN_GET_STRUCT_BKT %hd\n", field );
			break;
		}
		case IN_SET_STRUCT_BKT: {
			debug_decl( short, field );
			tree_t *val;
			debug_read_half( field );
			read_tree( val );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_BKT %hd\n", field );

			colm_tree_downref( prg, sp, val );
			break;
		}
		case IN_GET_RHS_VAL_BKT: {
			debug_decl( short, pos );
			debug_read_half( pos );

			debug( prg, REALM_BYTECODE, "IN_GET_RHS_VAL_BKT %hd\n", pos );
			break;
		}
		case IN_SET_RHS_VAL_BKT: {
			debug_decl( short, pos );
			tree_t *val;
			debug_read_half( pos );
			read_tree( val );

			debug( prg, REALM_BYTECODE, "IN_SET_RHS_VAL_BKT %hd\n", pos );

			colm_tree_downref( prg, sp, val );
			break;
		}
		case IN_SET_STRUCT_VAL_BKT: {
			consume_half(); //( field );
			consume_word(); //( val );

			debug( prg, REALM_BYTECODE, "IN_SET_STRUCT_VAL_BKT\n" );
			break;
		}
		case IN_PTR_ACCESS_BKT: {
			consume_word(); //( ptr );

			debug( prg, REALM_BYTECODE, "IN_PTR_ACCESS_BKT\n" );
			break;
		}
		case IN_SET_TOKEN_DATA_BKT: {
			word_t oldval;
			read_word( oldval );

			debug( prg, REALM_BYTECODE, "IN_SET_TOKEN_DATA_BKT\n" );

			head_t *head = (head_t*)oldval;
			string_free( prg, head );
			break;
		}
		case IN_FN: {
			switch ( *instr++ ) {
			case FN_VMAP_INSERT_BKT: {
				debug_decl( uchar, inserted );
				consume_half(); //( gen_id );
				debug_read_byte( inserted );
				consume_word(); //read_word( wmap_el );

				//map_el_t *map_el = (map_el_t*)wmap_el;

				debug( prg, REALM_BYTECODE, "FN_VMAP_INSERT_BKT %d\n",
						(int)inserted );

				break;
			}
			case FN_VMAP_REMOVE_BKT: {
				short gen_id;
				word_t wmap_el;
				read_half( gen_id );
				read_word( wmap_el );

				debug( prg, REALM_BYTECODE, "FN_VMAP_REMOVE_BKT\n" );

				/* Only the reverse code held the element the remove took out. */
				if ( wmap_el != 0 ) {
					colm_struct_delete( prg, sp, colm_generic_el_container( prg,
							(map_el_t*)wmap_el, gen_id ) );
				}
				break;
			}
			case FN_VMAP_SET_BKT: {
				short gen_id;
				uchar inserted;
				word_t wold;
				read_half( gen_id );
				read_byte( inserted );
				consume_word(); //( wmap_el );
				read_word( wold );

				debug( prg, REALM_BYTECODE, "FN_VMAP_SET_BKT\n" );

				/* A set that replaced a value kept the old value's reference
				 * here. */
				if ( !inserted ) {
					struct generic_info *gi = &prg->rtd->generic_info[gen_id];
					colm_value_release( prg, sp, gi->value_type, wold );
				}
				break;
			}

			case FN_VLIST_PUSH_TAIL_BKT: {
				break;
			}

			case FN_VLIST_PUSH_HEAD_BKT: {
				break;
			}

			case FN_SET_STRUCT_WEAK_BKT: {
				word_t wprev;
				consume_half(); //( field );
				read_word( wprev );

				debug( prg, REALM_BYTECODE, "FN_SET_STRUCT_WEAK_BKT\n" );

				/* The old cell, which no undo put back. */
				colm_weak_free( prg, (struct colm_weak*)wprev );
				break;
			}

			case FN_VLIST_POP_HEAD_BKT: {
				word_t wel;
				consume_half(); //( gen_id );
				read_word( wel );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_HEAD_BKT\n" );

				/* Only the reverse code held the element the pop took off. */
				colm_struct_delete( prg, sp, (struct colm_struct*)wel );
				break;
			}

			case FN_VLIST_POP_TAIL_BKT: {
				word_t wel;
				consume_half(); //( gen_id );
				read_word( wel );

				debug( prg, REALM_BYTECODE, "FN_VLIST_POP_TAIL_BKT\n" );

				/* Only the reverse code held the element the pop took off. */
				colm_struct_delete( prg, sp, (struct colm_struct*)wel );
				break;
			}

			default: {
				fatal( "UNKNOWN FUNCTION 0x%02x: -- reverse code downref\n", *(instr-1));
				assert(false);
			}}
			break;
		}
		default: {
			fatal( "UNKNOWN INSTRUCTION 0x%02x: -- reverse code downref\n", *(instr-1));
			assert(false);
			break;
		}
	}
	goto again;
}


