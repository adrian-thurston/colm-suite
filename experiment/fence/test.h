/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * The cases' table and their checks. Each case runs in a child of its own, as
 * group.name/mode, and passes when its exit status and the first line of its
 * stderr are what its entry expects.
 */

#ifndef _FENCE_TEST_H
#define _FENCE_TEST_H

#include "model.h"

/* ok: exit 0, nothing on stderr. fatal: exit 1 (model_stop). refused: exit 2
 * (model_refuse). lost: exit 3 (model_free). bug: exit 6 (model_bug), which
 * one case expects. A failed CHECK() exits 4. */
enum outcome { O_OK, O_FATAL, O_REFUSED, O_LOST, O_BUG };

struct expect
{
	enum outcome out;
	const char *msg;
};

#define EXPECT_OK { O_OK, 0 }
#define EXPECT_FATAL( msg ) { O_FATAL, "fatal: " msg }
#define EXPECT_REFUSED( msg ) { O_REFUSED, "refused: " msg }
#define EXPECT_LOST( msg ) { O_LOST, msg }
#define EXPECT_BUG( msg ) { O_BUG, "bug: " msg }

#define M_FENCE 1
#define M_OFF   2
#define M_BOTH  ( M_FENCE | M_OFF )

struct tcase
{
	const char *group;
	const char *name;
	void (*fn)( int fence );
	int modes;
	struct expect fence;
	struct expect off;
	int novalgrind;
};

void check_failed( const char *file, int line, const char *what )
		__attribute__ ((noreturn));
void check_dump( struct model *m, struct value v, const char *expect,
		const char *file, int line );
void check_path( struct model *m, struct path p, const char *expect,
		const char *file, int line );
void check_log( struct model *m, const char *expect, const char *file, int line );

#define CHECK( c ) do { if ( !( c ) ) check_failed( __FILE__, __LINE__, #c ); } while ( 0 )

/* The dump of v, which stays the caller's. */
#define CHECK_DUMP( m, v, s ) check_dump( m, v, s, __FILE__, __LINE__ )

/* The dump of what p reads. */
#define CHECK_PATH( m, p, s ) check_path( m, p, s, __FILE__, __LINE__ )

#define CHECK_LOG( m, s ) check_log( m, s, __FILE__, __LINE__ )

/* Each table ends with an entry whose group is nil. */
extern const struct tcase lifetime_cases[];
extern const struct tcase interfere_cases[];
extern const struct tcase copy_cases[];
extern const struct tcase results_cases[];

#endif
