/*
 * Copyright 2026 Adrian Thurston <thurston@colm.net>
 */

/*
 * fence-test [-v] [-V] [-l] [-1 NAME] [NAME...]
 *
 * Runs each case, as group.name/mode, in a forked child, and compares its exit
 * status and the first line of its stderr with what the case expects. A NAME
 * picks the cases whose full name, group.name or group it is. -l lists the
 * cases. -1 runs one case in this process, as its own outcome. -V runs each
 * case under valgrind, through -1. -v prints the stderr of every case.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>

#include "test.h"

static const struct tcase *const tables[] = {
	lifetime_cases,
	interfere_cases,
	copy_cases,
	results_cases,
	0
};

static const char *mode_names[] = { 0, "fence", "off" };

void check_failed( const char *file, int line, const char *what )
{
	fflush( stdout );
	fprintf( stderr, "check failed: %s:%d: %s\n", file, line, what );
	exit( 4 );
}

void check_dump( struct model *m, struct value v, const char *expect,
		const char *file, int line )
{
	char *got = value_dump( m, v );
	if ( strcmp( got, expect ) != 0 ) {
		fflush( stdout );
		fprintf( stderr, "check failed: %s:%d: dump is %s, expected %s\n",
				file, line, got, expect );
		exit( 4 );
	}
	free( got );
}

void check_path( struct model *m, struct path p, const char *expect,
		const char *file, int line )
{
	struct value v = path_get( m, &p );
	check_dump( m, v, expect, file, line );
	value_release( m, v );
}

void check_log( struct model *m, const char *expect, const char *file, int line )
{
	if ( strcmp( m->log, expect ) != 0 ) {
		fflush( stdout );
		fprintf( stderr, "check failed: %s:%d: log is \"%s\", expected \"%s\"\n",
				file, line, m->log, expect );
		exit( 4 );
	}
}

static void full_name( char *buf, size_t len, const struct tcase *c, int mode )
{
	snprintf( buf, len, "%s.%s/%s", c->group, c->name, mode_names[mode] );
}

/* Whether NAME is the case's full name, its group.name or its group. */
static int picked( const struct tcase *c, int mode, int argc, char **argv, int first )
{
	char full[256], short_name[256];
	int i;

	if ( first == argc )
		return 1;

	full_name( full, sizeof(full), c, mode );
	snprintf( short_name, sizeof(short_name), "%s.%s", c->group, c->name );
	for ( i = first; i < argc; i++ ) {
		if ( strcmp( argv[i], full ) == 0 || strcmp( argv[i], short_name ) == 0 ||
				strcmp( argv[i], c->group ) == 0 )
			return 1;
	}
	return 0;
}

static int expected_status( enum outcome out )
{
	switch ( out ) {
	case O_OK: return 0;
	case O_FATAL: return 1;
	case O_REFUSED: return 2;
	case O_LOST: return 3;
	case O_BUG: return 6;
	}
	return -1;
}

static char *read_all( int fd )
{
	size_t len = 0, cap = 1024;
	char *buf = malloc( cap );
	ssize_t r;

	while ( ( r = read( fd, buf + len, cap - len - 1 ) ) > 0 ) {
		len += r;
		if ( cap - len - 1 == 0 ) {
			cap *= 2;
			buf = realloc( buf, cap );
		}
	}
	buf[len] = 0;
	return buf;
}

static int run_case( const struct tcase *c, int mode, const char *self, int valgrind,
		int verbose )
{
	const struct expect *e = mode == M_FENCE ? &c->fence : &c->off;
	char name[256], got[512];
	char *err, *nl;
	int fds[2], status, code, pass;
	pid_t pid;

	full_name( name, sizeof(name), c, mode );

	if ( pipe( fds ) != 0 ) {
		perror( "pipe" );
		exit( 1 );
	}

	fflush( stdout );
	fflush( stderr );
	pid = fork();
	if ( pid == 0 ) {
		struct rlimit rl = { 4ul << 30, 4ul << 30 };
		close( fds[0] );
		dup2( fds[1], 2 );
		close( fds[1] );
		setrlimit( RLIMIT_AS, &rl );

		/* Valgrind is many times slower. */
		alarm( valgrind ? 1800 : 120 );

		if ( valgrind ) {
			execlp( "valgrind", "valgrind", "-q", "--error-exitcode=5",
					"--leak-check=full",
					"--errors-for-leak-kinds=definite,indirect",
					self, "-1", name, (char*)0 );
			fprintf( stderr, "cannot run valgrind\n" );
			_exit( 127 );
		}

		c->fn( mode == M_FENCE );
		exit( 0 );
	}

	close( fds[1] );
	err = read_all( fds[0] );
	close( fds[0] );
	waitpid( pid, &status, 0 );

	nl = strchr( err, '\n' );
	if ( nl != 0 )
		*nl = 0;

	if ( WIFSIGNALED( status ) ) {
		code = -1;
		snprintf( got, sizeof(got), "signal %d (%s)", WTERMSIG( status ),
				strsignal( WTERMSIG( status ) ) );
	}
	else {
		code = WEXITSTATUS( status );
		snprintf( got, sizeof(got), "exit %d, \"%s\"", code, err );
	}

	pass = code == expected_status( e->out ) &&
			( e->out == O_OK ? err[0] == 0 : strcmp( err, e->msg ) == 0 );

	if ( pass ) {
		printf( "ok %s\n", name );
	}
	else {
		printf( "FAIL %s: expected exit %d, \"%s\", got %s\n", name,
				expected_status( e->out ), e->msg != 0 ? e->msg : "", got );
	}
	if ( ( verbose || !pass ) && nl != 0 && nl[1] != 0 )
		printf( "    %s", nl + 1 );

	free( err );
	return pass;
}

/* -1 NAME: the case runs here, and its outcome is this process's. */
static int run_one( const char *name )
{
	int t, mode;
	const struct tcase *c;
	char full[256];

	for ( t = 0; tables[t] != 0; t++ ) {
		for ( c = tables[t]; c->group != 0; c++ ) {
			for ( mode = M_FENCE; mode <= M_OFF; mode++ ) {
				if ( !( c->modes & mode ) )
					continue;
				full_name( full, sizeof(full), c, mode );
				if ( strcmp( full, name ) == 0 ) {
					c->fn( mode == M_FENCE );
					return 0;
				}
			}
		}
	}
	fprintf( stderr, "no case %s\n", name );
	return 127;
}

int main( int argc, char **argv )
{
	int verbose = 0, valgrind = 0, list = 0, first = 1;
	int t, mode, cases = 0, failed = 0;
	const struct tcase *c;
	char self[PATH_MAX];
	ssize_t len;

	while ( first < argc && argv[first][0] == '-' ) {
		if ( strcmp( argv[first], "-v" ) == 0 )
			verbose = 1;
		else if ( strcmp( argv[first], "-V" ) == 0 )
			valgrind = 1;
		else if ( strcmp( argv[first], "-l" ) == 0 )
			list = 1;
		else if ( strcmp( argv[first], "-1" ) == 0 && first + 1 < argc )
			return run_one( argv[first + 1] );
		else {
			fprintf( stderr, "usage: %s [-v] [-V] [-l] [-1 NAME] [NAME...]\n",
					argv[0] );
			return 1;
		}
		first += 1;
	}

	len = readlink( "/proc/self/exe", self, sizeof(self) - 1 );
	if ( len < 0 ) {
		perror( "readlink" );
		return 1;
	}
	self[len] = 0;

	for ( t = 0; tables[t] != 0; t++ ) {
		for ( c = tables[t]; c->group != 0; c++ ) {
			for ( mode = M_FENCE; mode <= M_OFF; mode++ ) {
				if ( !( c->modes & mode ) || !picked( c, mode, argc, argv, first ) )
					continue;
				if ( list ) {
					char full[256];
					full_name( full, sizeof(full), c, mode );
					printf( "%s\n", full );
					continue;
				}
				if ( valgrind && c->novalgrind )
					continue;
				cases += 1;
				if ( !run_case( c, mode, self, valgrind, verbose ) )
					failed += 1;
			}
		}
	}

	if ( !list )
		printf( "%d cases, %d failed\n", cases, failed );
	return failed > 0 ? 1 : 0;
}
