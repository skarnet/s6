/* ISC license. */

#include <string.h>
#include <limits.h>

#include <skalibs/types.h>
#include <skalibs/envexec.h>
#include <skalibs/tai.h>
#include <skalibs/stralloc.h>
#include <skalibs/genalloc.h>
#include <skalibs/djbunix.h>

#include <s6/fdholder.h>

#define USAGE "s6-fdholder-getdump [ -t timeout ] socket prog..."
#define dieusage() strerr_dieusage(100, USAGE)
#define add(s, len) do { if (!stralloc_catb(&modif, (s), len)) strerr_diefusys(111, "build environment string") ; } while (0)
#define add0() do { if (!stralloc_0(&modif)) strerr_diefusys(111, "build environment string") ; } while (0)


enum gola_e
{
  GOLA_TIMEOUT,
  GOLA_N
} ;

int main (int argc, char const *const *argv, char const *const *envp)
{
  static gol_arg const rgola[] =
  {
    { .so = 't', .lo = "timeout", .i = GOLA_TIMEOUT },
  } ;
  s6_fdholder_t a = S6_FDHOLDER_ZERO ;
  genalloc dump = GENALLOC_ZERO ;
  tain deadline = TAIN_INFINITE_RELATIVE ;
  tain halfinfinite ;
  char const *wgola[GOLA_N] = { 0 } ;
  PROG = "s6-fdholder-getdump" ;

  {
    unsigned int golc = gol_main(argc, argv, 0, 0, rgola, sizeof(rgola) / sizeof(gol_arg const), 0, wgola) ;
    argc -= golc ; argv += golc ;
    if (argc < 2) dieusage() ;
  }

  if (wgola[GOLA_TIMEOUT])
  {
    unsigned int t ;
    if (!uint0_scan(wgola[GOLA_TIMEOUT], &t)) dieusage() ;
    if (t) tain_from_millisecs(&deadline, t) ;
  }

  tain_now_set_stopwatch_g() ;
  tain_add_g(&deadline, &deadline) ;
  if (!s6_fdholder_start_g(&a, argv[0], &deadline))
    strerr_diefu2sys(111, "connect to a fd-holder daemon at ", argv[0]) ;
  if (!s6_fdholder_getdump_g(&a, &dump, &deadline))
    strerr_diefu1sys(1, "get dump") ;
  s6_fdholder_end(&a) ;
  tain_half(&halfinfinite, &tain_infinite_relative) ;
  tain_add_g(&halfinfinite, &halfinfinite) ;

  {
    stralloc modif = STRALLOC_ZERO ;
    size_t n = genalloc_len(s6_fdholder_fd_t, &dump) ;
    size_t l ;
    char fmt[UINT_FMT] ;
    if (n > UINT_MAX) strerr_dief1x(100, "dump exceeds maximum size") ;

    add("S6_FD#=", 7) ; 
    l = uint_fmt(fmt, n) ;
    add(fmt, l) ;
    add0() ;

    for (unsigned int i = 0 ; i < n ; i++)
    {
      s6_fdholder_fd_t *p = genalloc_s(s6_fdholder_fd_t, &dump) + i ;
      if (uncoe(p->fd) < 0) strerr_diefu1sys(111, "uncoe") ;
      add("S6_FD_", 6) ;
      l = uint_fmt(fmt, i) ;
      add(fmt, l) ;
      add("=", 1) ;
      l = uint_fmt(fmt, p->fd) ;
      add(fmt, l) ;
      add0() ;
      add("S6_FDID_", 8) ;
      l = uint_fmt(fmt, i) ;
      add(fmt, l) ;
      add("=", 1) ;
      add(p->id, strlen(p->id) + 1) ;
      add("S6_FDLIMIT_", 11) ;
      l = uint_fmt(fmt, i) ;
      add(fmt, l) ;
      if (tain_less(&p->limit, &halfinfinite))
      {
        char tmp[TIMESTAMP] ;
        add("=", 1) ;
        l = timestamp_fmt(tmp, &p->limit) ;
        add(tmp, l) ;
      }
      add0() ;
    }
    xmexec_n(argv+1, modif.s, modif.len, 1 + 3*n) ;
  }
}
