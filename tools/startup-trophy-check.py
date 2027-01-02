#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The startup producer, an unlock, real queue and notice conversion with
synthetic set data, with the game's unlock pop-ups (chv_unlock_said) said and
not."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
launch = (root/'src/launch_screen.c').read_text()
main = (root/'src/main.c').read_text()
a = launch.index('if (chv_unlock_said() && (active[0] || (chv_count() > 0 && !first_play)))')
producer = launch[a:launch.index('\n\t}',a)+3]
a = main.index('notice notice_of(const nq_item *it)\n{')
convert = main[a:main.index('\n}',a)+2]
a = main.index('static void on_cheevo_unlocked(int id)\n{')
unlock = main[a:main.index('\n}',a)+2]
code = r"""
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cheevos.h"
#include "notice.h"
#include "noticeq.h"
static noticeq g_nq;
static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL: %s\n",#x); failures++; } } while (0)
#define T(id) "%d of %d unlocked"
#define TN(id, n) "%d points"
#define CFG_STR 256
static bool popups = true, news = true;
static int noted, saved;
bool chv_unlock_said(void) { return popups; }
bool chv_note_unlock_at(int id, long when, bool hardcore, bool offline)
{ (void)id; (void)when; (void)hardcore; (void)offline; noted++; return news; }
static bool net_online(void) { return true; }
static bool save_it(void) { saved++; return true; }
#define chv_earned_save() save_it()
#define chv_count() count
#define chv_earned() earned
#define chv_game_title() title
#define look_zyper_off() false
static void start(const char *active, bool first_play, int earned, int count, const char *title)
{
""" + producer + "\n}\n" + convert + r"""
#undef T
#define T(id) "%d points"
#undef chv_count
#undef chv_earned
#undef chv_game_title
#define chv_count() 2
#define chv_earned() 2
#define chv_game_title() "The game"
#define chv_points_total() 15
static const cheevo ACH[2] = { { .id = 7, .points = 10, .title = "First Blood" }, { .id = 8 } };
#define chv_at(i) (&ACH[i])
#define chv_source() "set"
#define rb_file(src, badge, p, n) ((void)(badge))
static void notice_queue(nq_kind kind, int id, int ms, const char *head, const char *body,
                         const char *badge, int value, int target)
{
 nq_item it = { .kind = kind, .id = id, .ms = ms, .value = value, .target = target };
 (void)badge;
 snprintf(it.head,sizeof it.head,"%s",head); snprintf(it.body,sizeof it.body,"%s",body);
 nq_push(&g_nq,&it);
}
""" + unlock + r"""
int main(void)
{
 char title[240];
 memset(title,'T',sizeof title-1); title[sizeof title-1]=0;
 nq_item item={0}, alert={.kind=NQ_ALERT,.ms=1000,.art=TOASTART_HOT};
 nq_clear(&g_nq);
 start("",true,0,17,"first play");
 start("",false,0,0,"no set");
 CHECK(g_nq.n==0);
 nq_push(&g_nq,&alert);
 start("active",false,3,17,title);
 start("",false,17,17,"completed");
 CHECK(g_nq.n==3);
 CHECK(nq_next(&g_nq,10,&item) && item.kind==NQ_ALERT && item.art==TOASTART_HOT);
 CHECK(nq_next(&g_nq,1310,&item) && item.kind==NQ_SET && item.ms==3000);
 notice n=notice_of(&item);
 CHECK(!strcmp(n.head,"3 of 17 unlocked"));
 CHECK(strlen(n.body)==sizeof item.body-1 && !strncmp(n.body,title,sizeof item.body-1));
 CHECK(item.art==TOASTART_TROPHY && n.art==TOASTART_TROPHY && toastart(n.art,false)!=NULL);
 CHECK(!n.gray && !n.won && !n.zyper);
 CHECK(!nq_next(&g_nq,4609,&item));
 CHECK(nq_next(&g_nq,4610,&item) && item.ms==3000 && !strcmp(item.head,"17 of 17 unlocked"));
 CHECK(notice_of(&item).art==TOASTART_TROPHY);
 CHECK(notice_of(&(nq_item){.kind=NQ_SET}).art==TOASTART_NONE);
 CHECK(notice_of(&(nq_item){.kind=NQ_SET,.art=TOASTART_PAD}).art==TOASTART_PAD);
 /* An unlock and mastery: said, kept and written once */
 nq_clear(&g_nq);
 on_cheevo_unlocked(7);
 CHECK(g_nq.n==2 && noted==1 && saved==1);
 CHECK(g_nq.q[0].kind==NQ_UNLOCK && !strcmp(g_nq.q[0].body,"First Blood"));
 /* Off for every game or for this one: kept and written the same, nothing said */
 nq_clear(&g_nq);
 popups=false;
 on_cheevo_unlocked(7);
 CHECK(g_nq.n==0 && noted==2 && saved==2);
 start("active",false,3,17,"quiet");
 CHECK(g_nq.n==0);
 /* An alert of the handheld's own still comes */
 nq_push(&g_nq,&alert);
 CHECK(g_nq.n==1);
 if (!failures) puts("startup count and unlock: pop-ups on and off, trophy, first play, long title, all earned, queue and unrelated notices ok");
 return failures!=0;
}
"""
if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp)/'count.c'
        src.write_text(code)
        flags = shlex.split(subprocess.check_output(['pkg-config','--cflags','sdl2'],text=True))
        out = Path(tmp)/'count'
        subprocess.run([*shlex.split(os.environ.get('CC','cc')), '-std=gnu11','-Wall','-Isrc',*flags,
                        str(src),'src/noticeq.c','src/toastart.c','-o',str(out)],cwd=root,check=True)
        raise SystemExit(subprocess.run([str(out)],cwd=root).returncode)
