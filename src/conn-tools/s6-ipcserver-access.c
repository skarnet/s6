/* ISC license. */

#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>

#include <skalibs/gccattributes.h>
#include <skalibs/types.h>
#include <skalibs/envexec.h>
#include <skalibs/cdb.h>
#include <skalibs/djbunix.h>
#include <skalibs/socket.h>

#include <s6/config.h>
#include <s6/accessrules.h>

#ifdef S6_USE_EXECLINE
#include <execline/config.h>
#endif

#define NAME "s6-ipcserver-access"
#define USAGE NAME " [ -v verbosity ] [ -e | -E ] [ -l localname ] [ -i rulesdir | -x rulesfile ] prog..."

#define dieusage() strerr_dieusage(100, USAGE)
#define dienomem() strerr_diefusys(111, "update environment")
#define X() strerr_dief(101, "internal inconsistency. Please submit a bug-report.")

enum golb_e
{
  GOLB_NOENV = 0x01,
  GOLB_ACCEPT = 0x02
} ;

enum gola_e
{
  GOLA_VERBOSITY,
  GOLA_LOCALNAME,
  GOLA_RULESDIR,
  GOLA_RULESFILE,
  GOLA_N
} ;

static unsigned int verbosity = 1 ;


 /* Logging */

static inline void log_accept (uid_t uid, gid_t gid)
{
  char fmtuid[UID_FMT] ;
  char fmtgid[GID_FMT] ;
  fmtuid[uid_fmt(fmtuid, uid)] = 0 ;
  fmtgid[gid_fmt(fmtgid, gid)] = 0 ;
  strerr_warni("allow", " uid ", fmtuid, " gid ", fmtgid) ;
}

static inline void die_deny (uid_t uid, gid_t gid, char const *reason)
{
  char fmtuid[UID_FMT] ;
  char fmtgid[GID_FMT] ;
  fmtuid[uid_fmt(fmtuid, uid)] = 0 ;
  fmtgid[gid_fmt(fmtgid, gid)] = 0 ;
  strerr_warni("deny",  " uid ", fmtuid, " gid ", fmtgid, " (", reason, ")") ;
  _exit(1) ;
}


 /* Checking */

static inline s6_accessrules_result_t check_cdb (uid_t uid, gid_t gid, char const *file, s6_accessrules_params_t *params)
{
  cdb c = CDB_ZERO ;
  s6_accessrules_result_t r ;
  if (!cdb_init(&c, file)) strerr_diefusys(111, "cdb_init ", file) ;
  r = s6_accessrules_uidgid_cdb(uid, gid, &c, params) ;
  cdb_free(&c) ;
  return r ;
}

static inline void check (s6_accessrules_params_t *params, char const *rulesfile, char const *rulesdir, uid_t uid, gid_t gid, int defaultaccept)
{
  char const *what ;
  char const *where ;
  s6_accessrules_result_t r = S6_ACCESSRULES_NOTFOUND ;
  if (rulesdir)
  {
    what = "fs" ;
    where = rulesdir ;
    r = s6_accessrules_uidgid_fs(uid, gid, rulesdir, params) ;
  }
  else if (rulesfile)
  {
    what = "cdb" ;
    where = rulesfile ;
    r = check_cdb(uid, gid, rulesfile, params) ;
  }
  else if (verbosity >= 2) strerr_warnw("invoked without a ruleset!") ;

  switch (r)
  {
    case S6_ACCESSRULES_ERROR : strerr_diefusys(111, "check ", what, " ruleset in ", where) ;
    case S6_ACCESSRULES_ALLOW : return ;
    case S6_ACCESSRULES_DENY : die_deny(uid, gid, "explicit") ;
    case S6_ACCESSRULES_NOTFOUND : if (defaultaccept) return ; else die_deny(uid, gid, "default policy") ;
    default : X() ;
  }
}

int main (int argc, char const *const *argv)
{
  static gol_bool const rgolb[] =
  {
    { .so = 'e', .lo = "environment", .clear = GOLB_NOENV, .set = 0 },
    { .so = 'E', .lo = "no-environment", .clear = 0, .set = GOLB_NOENV },
    { .so = 'A', .lo = "no-default-accept", .clear = GOLB_ACCEPT, .set = 0 },
    { .so = 'a', .lo = "default-accept", .clear = 0, .set = GOLB_ACCEPT },
  } ;
  static gol_arg const rgola[] =
  {
    { .so = 'v', .lo = "verbosity", .i = GOLA_VERBOSITY },
    { .so = 'l', .lo = "localname", .i = GOLA_LOCALNAME },
    { .so = 'i', .lo = "rulesdir", .i = GOLA_RULESDIR },
    { .so = 'x', .lo = "rulesfile", .i = GOLA_RULESFILE },
  } ;
  uint64_t wgolb = 0 ;
  char const *wgola[GOLA_N] = { 0 } ;
  s6_accessrules_params_t params = S6_ACCESSRULES_PARAMS_ZERO ;
  char const *proto ;
  size_t protolen ;
  uid_t uid = 0 ;
  gid_t gid = 0 ;
  char prog_storage[PROG_pid_len(NAME)] ;
  PROG_pid_fill(prog_storage, NAME) ;
  PROG = prog_storage ;

  {
    unsigned int golc = GOL_main(argc, argv, rgolb, rgola, &wgolb, wgola) ;
    argc -= golc ; argv += golc ;
    if (!argc) dieusage() ;
  }

  if (!*argv[0]) dieusage() ;

  if (wgola[GOLA_VERBOSITY])
  {
    if (!uint0_scan(wgola[GOLA_VERBOSITY], &verbosity)) dieusage() ;
  }

  proto = getenv("PROTO") ;
  if (!proto) strerr_dienotset(100, "PROTO") ;
  protolen = strlen(proto) ;

  {
    char const *x ;
    char tmp[protolen + 11] ;
    memcpy(tmp, proto, protolen) ;
    memcpy(tmp + protolen, "REMOTEEUID", 11) ;
    x = getenv(tmp) ;
    if (!x) strerr_dienotset(100, tmp) ;
    if (!uid0_scan(x, &uid)) strerr_dieinvalid(100, tmp) ;
    tmp[protolen + 7] = 'G' ;
    x = getenv(tmp) ;
    if (!x) strerr_dienotset(100, tmp) ;
    if (!gid0_scan(x, &gid)) strerr_dieinvalid(100, tmp) ;
  }

  check(&params, wgola[GOLA_RULESFILE], wgola[GOLA_RULESDIR], uid, gid, !!(wgolb & GOLB_ACCEPT)) ;
  if (verbosity) log_accept(uid, gid) ;

  if (wgolb & GOLB_NOENV)
  {
    char tmp[protolen + 11] ;
    memcpy(tmp, proto, protolen) ;
    memcpy(tmp + protolen, "REMOTEEUID", 11) ;
    if (!env_addmodif(&params.env, "PROTO", 0)) dienomem() ;
    if (!env_addmodif(&params.env, tmp, 0)) dienomem() ;
    tmp[protolen + 7] = 'G' ;
    if (!env_addmodif(&params.env, tmp, 0)) dienomem() ;
    memcpy(tmp + protolen + 6, "PATH", 5) ;
    if (!env_addmodif(&params.env, tmp, 0)) dienomem() ;
    memcpy(tmp + protolen, "LOCALPATH", 10) ;
    if (!env_addmodif(&params.env, tmp, 0)) dienomem() ;
    memcpy(tmp + protolen, "CONNNUM", 8) ;
    if (!env_addmodif(&params.env, tmp, 0)) dienomem() ;
  }
  else
  {
    char tmp[protolen + 10] ;
    memcpy(tmp, proto, protolen) ;
    memcpy(tmp + protolen, "LOCALPATH", 10) ;
    if (wgola[GOLA_LOCALNAME])
    {
      if (!env_addmodif(&params.env, tmp, wgola[GOLA_LOCALNAME])) dienomem() ;
    }
    else
    {
      char curname[IPCPATH_MAX+1] ;
      int dummy ;
      if (ipc_local(0, curname, IPCPATH_MAX+1, &dummy) < 0)
        strerr_diefusys(111, "ipc_local") ;
      if (!env_addmodif(&params.env, tmp, curname)) dienomem() ;
    }
  }

  if (params.exec.len)
#ifdef S6_USE_EXECLINE
  {
    char *specialargv[4] = { EXECLINE_EXTBINPREFIX "execlineb", "-Pc", params.exec.s, 0 } ;
    xmexec_m((char const *const *)specialargv, params.env.s, params.env.len) ;
  }
#else
  strerr_warnw("exec file found but ignored because s6 was compiled without execline support!") ;
#endif
  xmexec_m(argv, params.env.s, params.env.len) ;
}
