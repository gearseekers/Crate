/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* app.h - Crate itself. The name lives here and nowhere else. */
#ifndef APP_H
#define APP_H
#include "core.h"
#define APP "Crate"
#define CMD "crate"
#define AUTHOR "Nicholas Cole / Gear Seekers"
#define VERSION "0.17"
#define VERDATE "30.12.2026"
#define PATHN 320

/* amiga layer extras (rt_amiga.c) */
int ask(const char *q); int run_command(const char *cmd); int sys_ks(void); int sys_cpu(void);
int program_home(char *o, u32 n, int file); void net_cleanup(void);
int app_main(int ac, char **av);
int guarded(int (*fn)(int, char **), int ac, char **av); int open_window_apart(void);

/* ---- the window (gui.c) ---- */
extern int g_ui;
extern int g_movable; int ui_drawer(const char *title, const char *now, char *o); void ui_clear(void);
void settings(void); int gui_run(void); void gui_close(void);
void ui_text(const char *s); int ui_ask(void); int ui_stop(void); void step(const char *what, u32 i, u32 n); void hash_note(const char *path, u32 at, u32 of); extern void (*g_hash_note)(const char *, u32, u32); void ui_progress(const char *what, u32 percent);
int command(int ac, char **av);                           /* one command, options and all */

/* ---- where our own things live ---- */
const char *home(char *o, const char *f, ...) __attribute__((format(printf, 2, 3)));   /* o must hold PATHN */
void db_name(const char *id, char o[32]);                 /* short, unique file name for a package id */

/* ---- repositories ---- */
typedef struct { char id[32], url[256], key[48]; } Repo;
#define MAXREPO 40
#ifdef FAULTS                                             /* the tests have no https */
#define GH_STRICT(u) (!cincmp(u, "https://", 8))
#define GH_SAFE(u) 1
#else
#define GH_STRICT(u) 1
#define GH_SAFE(u) (!cincmp(u, "https://", 8))
#endif
#define SELF "crate"                                      /* Crate is a package too: this one, from this source, goes into Crate's own drawer */
#define SELFREPO "gearseekers"
#define GS_URL "http://repo.crateapp.xyz"
#define SITE_URL "http://crateapp.xyz"
#define SITE_TLS "https://crateapp.xyz"
#define GS_WAS "http://packages.gearseekers.co"           /* where 0.9 looked. It must keep answering for as long as anyone may still have 0.9 */
#define GS_KEY "ud9SnpsElz1nUA9wDZJbbxqoO9iu5Pl/w/P7b+Bq5/k="
int repo_presets(int add);                                /* how many of the preset sources are missing; add = put them back */
void adopt_self(void);
extern Repo g_repo[MAXREPO]; extern int g_nrepo;
void repos_load(void); int repos_save(void); int repo_index(const char *id);
int repo_update(int r);
typedef struct { char full[100], desc[160]; u32 stars; int have; } GhHit;                    /* a project found on GitHub; have: it is one of the sources already */
#define MAXGH 40
extern GhHit *g_gh; extern int g_ngh; extern u32 g_ghall; int gh_ready(void); int gh_search(const char *words); void gh_have(void);
extern int gh_full; int gh_is(const char *url); int gh_url(const char *s, const char *word, char *o, u32 n); int gh_fetch(int r, const char *to); int c_github(char **w, int n);      /* a GitHub project as a source (github.c) */

/* ---- a package, read from a catalogue ---- */
typedef struct { char id[64], min[32]; } Dep;
typedef struct {
    char id[64], name[80], version[48], sortver[48], category[32], desc[600], sha[65], minks[12], mincpu[12], arch[128];
    char *url[6]; int nurl;
    Dep dep[24]; int ndep; char conf[8][64]; int nconf; char prov[8][64]; int nprov;
    u32 size; char cap[48];                               /* cap: first feature we do not have. tls: no checksum, so it must come over checked https */
    char *json, *notes; u32 rec, reclen, schema; int hasrec, buildonly, repo, tls; char bad[80];
    int aminet, raw, data, inst; char apath[64], asize[10], requires[160], block[160]; u32 aday;   /* only for files from Aminet */
    char into[PATHN];                                     /* the drawer its own drawer goes in; "" = the usual one */
    char over[PATHN];                                     /* taking on a copy installed by hand: the file that was found */
    int adopted; char root[PATHN], loose[PATHN], as[128];          /* taken on earlier: its own drawer, whatever that is called; loose = it lies among other things, and only this file and its companions are ours; as = what the archive calls it, when that is something else */
} Pkg;
Pkg *pkg_parse(const char *json, u32 len); void pkg_free(Pkg *);
typedef struct { u32 off, len, size; u8 ok; char id[64], name[80], version[48], sortver[48], category[32], desc[600], prov[256]; } Rec;
int cat_build(int r, const char *json, u32 len, char *why, u32 n);  /* json -> compact index */
int cat_each(int r, int (*cb)(void *, const Rec *), void *u);
u32 cat_serial(int r, u32 *count);                         /* indexVersion of what we hold, 0 = none */
Pkg *cat_find(int r, const char *id);
Pkg *find_pkg(const char *spec);                           /* "id" or "repo:id", honouring repository order */
Pkg *find_provider(const char *what);
int has_tls(void); int need_tls(const Pkg *p); int gh_fake(void);
const char *cannot_run(const Pkg *p);                      /* 0 = this Amiga can use it */

/* ---- network ---- */
int http_get(const char *url, const char *to, u32 expect, u32 max, int strict, char *why, u32 n);
int tls_start(int sock, const char *host, int strict, int (*wait)(int wr), char *why, u32 n);
i32 tls_io(int wr, void *b, u32 n, int (*wait)(int wr));
void tls_stop(void); void tls_close(void); int tls_on(void); const char *tls_kind(void);

/* ---- what is installed ---- */
typedef struct { char *path, sha[65]; } RFile;
typedef struct { char kind, *name, *path; } RBack;         /* kind O = was there before us, U = the user's changed copy */
typedef struct {
    char id[64], version[48], sortver[48], repo[32]; int autoinst, held;      /* held: the user wants it left at this version */
    char name[80], desc[120], apath[64], asize[10], into[PATHN], root[PATHN], loose[PATHN], as[128]; int adopted; u32 aday;
    RFile *f; u32 nf; RBack *b; u32 nb; char **m; u32 nm; char **dep; u32 nd; char **prov; u32 np; char **s; u32 ns; char **x; u32 nx; char **use; u32 nu; int inst; char **y; u32 ny; /* inst: its own installer put it there; y: the names of its blocks in S:User-Startup */      /* use: packages it turned out to need, though its own source does not say so */
} Rcpt;
Rcpt *rc_new(void); Rcpt *rc_load(const char *id); void rc_free(Rcpt *); int rc_save(const Rcpt *, const char *path);
void rc_file(Rcpt *, const char *path, const char *sha); void rc_back(Rcpt *, char kind, const char *name, const char *path);
void rc_str(char ***a, u32 *n, const char *s);
int rc_each(int (*cb)(void *, Rcpt *), void *u);           /* cb must not keep the Rcpt */
RFile *rc_find(Rcpt *, const char *path);

/* ---- plan ---- */
enum { W_SYSTEM, W_FREE, W_FIXED, W_SELF };                /* only system drawers; anywhere the user likes; its own instructions name SYS:Programs; Crate itself */
int plan_where(const Pkg *); int mui_elsewhere(const char *id);
enum { IT_COPY = 1, IT_ICON, IT_STARTUP };
typedef struct { int kind; u32 ent; char *dest; const char *text; u8 script; } Item;
typedef struct { Item *it; u32 n, cap; char *pre, *post, *rem; char why[200], note[400], where[PATHN], lib[40], root[PATHN], loose[PATHN], as[128]; int nlib, other; } Plan;      /* other: the archive is not of the program that was found */
int plan_make(const Pkg *, const Lha *, Plan *); void plan_free(Plan *);
void plan_scripts(const Pkg *, Plan *);                    /* only the parts the user must see before agreeing */
extern char g_programs[PATHN], g_downloads[PATHN];

/* ---- Aminet ---- */
typedef struct { char dir[16], desc[44]; u32 start, end, n; } ADir;
typedef struct { u32 off; int dir; u16 age; char name[40], size[10], desc[100]; } ARec;
extern ADir *g_ad; extern int g_nad; extern u32 g_amcount, g_amday, g_nrecent;
u32 now_day(void); int am_open(void); void am_ram(void); void am_close(void); void am_release(void); int am_update(int always);
int am_rec(u32 off, ARec *); u32 am_recent(u32 i); u32 am_find(const char *path); int am_newer(const Rcpt *);
void am_scan(u32 a, u32 b, const char *words); int am_step(u32 slice, int (*cb)(void *, u32 off, int dir, const u8 *rec), void *u); u32 am_done(void);
int am_fetch(const char *path, const char *to, u32 max, char *why, u32 n); char *am_readme(const ARec *, char *why, u32 n);
Pkg *am_pkg(const char *path); void am_id(const char *path, char *o, u32 n); int am_arch(const char *a, char *why, u32 n);
int c_aminet(char **w, int n);
const char *src_name(const Pkg *p);                       /* the repository it comes from, or "aminet" */

/* ---- what was here before (past.c) ---- */
extern int o_yes, o_dry, o_all;
void past_start(void); void past_end(void); void past_did(const Pkg *, const Rcpt *was, const char *ar, int autoinst); void past_removed(const Rcpt *); int past_has(const Rcpt *);
int c_undo(void); int c_back(const char *id); int c_hold(char **w, int n, int on); int c_repair(char **w, int n); int c_open(const char *id);
int download(Pkg *p, char *to); int place(Pkg *p, const Rcpt *r, const char *choice); int wb_open(const char *path);

/* ---- what the user installed without us (found.c) ---- */
typedef struct { char flag, repo[32], id[64], have[48], ver[48], name[80], desc[100], path[PATHN]; u32 kb; } Found;     /* repo "aminet": id is the path there */
int c_find(char **w, int n); int c_ignore(char **w, int n); int found_each(int (*cb)(void *, const Found *), void *u);
int found_get(const char *id, Found *f); int found_mark(const char *id, const char *path, char flag); int found_state(const Found *f, char *ver, u32 n);
int do_adopt(const Pkg *, const char *archive);            /* write down what is there already: 1 done, 2 the program differs, 0 no */
int rc_forget(const char *id); extern int g_other; int c_forget(const char *id); void past_adopted(const Pkg *, const char *ar);

/* ---- pictures (pic.c) ---- */
#define MAXPIC 6
typedef struct { u16 w, h; u8 pal[768], *px; } Pic;
typedef struct { int repo, n; u32 off, len; struct { u8 sha[32]; u32 size; u16 w, h; char cap[64]; } p[MAXPIC]; } PicSet;
extern int g_pics; void pics_setting(void); void pics_load(void); void pics_free(void); int pic_find(const char *id, PicSet *);
Pic *pic_thumb(const PicSet *); Pic *pic_full(const PicSet *, int i); void pic_free(Pic *); void pics_update(int r, const char *file, const char *sha, u32 size); int c_pictures(const char *w);

/* ---- setting itself up (setup.c) ---- */
int c_setup(const char *to); int first_run(void); void home_to(const char *dir); int home_dirs(void); int net_there(void);
int copy_file(const char *a, const char *b); void file_ver(const char *path, const char *name, char *o, u32 n); void drawer_icon(const char *dir); int startup_set(const char *id, const char *text);
u32 text_kb(const char *s); int c_update(void); int c_install(char **w, int n);

/* ---- telling about updates, and taking a setup along (extra.c) ---- */
int startup_check(void); int c_drawer(const char *d); extern int g_startupd;
int c_notify(const char *w); int notify_on(void); int c_check(int startup); int c_save(const char *to); int c_news(const char *id); void show_notes(const Pkg *, int max, const char *in);
int upd_each(int (*cb)(void *, Rcpt *, const Pkg *), void *u);      /* everything with a newer version, held ones left out. The Pkg is 0 for Aminet */
int ui_file(const char *title, const char *name, int save, char *o);

/* ---- what a program needs and nobody wrote down (needs.c) ---- */
typedef struct { char t[80]; int l, no; u32 n; } Look;
void look_clear(void); void look_feed(Look *, const u8 *p, u32 n);
void needs_save(int r, const char *json, u32 len); Pkg *needs_pkg(const char *w, int *opt);
void needs_note(const char *id, const char *name, int file); int needs_look(const char *id); int needs_count(void); void needs_drop(void);
int needs_list(int (*add)(void *, Pkg *, const char *), void *u, int all); void needs_done(void); void past_more(void);

/* ---- floppy images (disk.c) ---- */
int is_image(const char *name); int arc_open(Lha *, File **, const char *name, int raw); void arc_done(void);

/* ---- programs with an installer of their own (inst.c) ---- */
typedef struct { int kind; u16 from; char file[400], app[80], min[20], def[20]; } Inst;      /* kind 1: for Installer, 2: an AmigaDOS script; it runs in the drawer that ends at file + from */
int inst_find(File *, const Lha *, Inst *); int do_installer(const Pkg *, File *, const Lha *, const Inst *, int autoinst, const char *owner_of(void *, const char *), void *);
int inst_recover(void); void watch_off(void); int copy_keep(const char *a, const char *b); char *inst_unblock(Rcpt *, char *text);
void inst_drop(const char *id); int inst_can_back(const char *id); int inst_back(const char *id);
int unpack_to(File *, const LhaEnt *, const char *path);
u32 ui_sig(void); void ui_pump(void); void ui_hold(int on); extern int o_inst; extern const char *g_go, *g_nogo;

/* ---- a report, a suggestion (report.c), and the language it all is in (lang.c) ---- */
void said(const char *); void said_start(void); void said_end(const char *what, int rc); void said_lost(void);
int c_report(char **w, int n); int c_suggest(char **w, int n); int screen_says(char *o, u32 n); const char *lang_name(void); void lang_load(void); void lang_again(void); int c_language(const char *); int lang_each(int (*cb)(void *, const char *name, const char *own), void *);
int http_post(const char *url, const char *body, const char *to, char *why, u32 n);

/* ---- doing it ---- */
int rc_replace(const Rcpt *);                             /* change a record, power cut or not */
int do_install(const Pkg *, const char *archive, int autoinst);
int do_remove(const char *id);
int recover(void); int do_recover(void);                                      /* finish or undo whatever was interrupted */
const char *on_system(const char *id, char *o, u32 n);     /* a dependency the user already has, installed by hand */
#endif
