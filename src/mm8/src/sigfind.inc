/* 差し込み先を実行時に探す部品。型は tools/sigtool.py が原本の exe から作った sigs.h の表。
   使い方: 一つの .c で #define SIG_IMPL してから取り込み、書き換えを始める前に sig_init() を一度呼ぶ。
           VA(0x4b51a0) は「sigs.h の目印 0x4b51a0 の型が当たった所」を返す。番地そのものは使わない。
           見つからなければ 0。sig_init() は見つからなかった数を返すので、0 でなければ差し込まない */
#ifndef SIGFIND_INC
#define SIGFIND_INC
#include <windows.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* key: 型を作った版での番地（目印）、anchor: 型の中の珍しい 2 バイトの位置、off: 一致位置からの距離
   kind 0: その位置 / 1: その位置の 4 バイト値 / 2: その位置の rel32 の行き先 / 3: データの中身。どれも最後に add を足す */
typedef struct { uint32_t key; const char *pat; short anchor, off; int kind, add; } SigRow;
int sig_init(void);
uintptr_t sig_va(uint32_t key);
void sig_reset(void);            /* もう一度探し直す（暗号化された exe が解かれるのを待つとき） */
extern HMODULE g_sigmod;         /* 探す先。0 なら exe。DLL の中を探すなら sig_init の前に入れる */
uint32_t sig_missing(int n);     /* 見つからなかった n 番目の目印（記録用）。無ければ 0 */
#ifdef __cplusplus
}
#endif
#define VA(key) sig_va((uint32_t)(key))
#endif

#if defined(SIG_IMPL) && !defined(SIG_IMPL_DONE)
#define SIG_IMPL_DONE
#include "sigs.h"
#define SIG_N ((int)(sizeof g_sigrows / sizeof g_sigrows[0]))
#define SIG_MAXLEN 256
static uintptr_t g_sigval[sizeof g_sigrows / sizeof g_sigrows[0]];    /* 目印ごとの答え。同じ目印の行はどれも同じ値 */
static int g_sigdone, g_sigmiss;
HMODULE g_sigmod;
void sig_reset(void) { g_sigdone = 0; }

static int sig_hex(char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; }

/* 型を読んで長さを返す。伏せ字は msk 0 */
static int sig_parse(const char *s, uint8_t *b, uint8_t *msk)
{
    int n = 0;
    while (*s && n < SIG_MAXLEN) {
        if (*s == ' ') { s++; continue; }
        if (*s == '?') { b[n] = 0; msk[n] = 0; }
        else { b[n] = (uint8_t)(sig_hex(s[0]) << 4 | sig_hex(s[1])); msk[n] = 0xff; }
        n++; s += 2;
    }
    return n;
}

int sig_init(void)
{
    uint8_t *base = (uint8_t *)(g_sigmod ? g_sigmod : GetModuleHandleA(NULL));
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    typedef struct { uint8_t b[SIG_MAXLEN], m[SIG_MAXLEN]; int len, hits, next; uint8_t *at; } Work;
    Work *w; int *head; int i, j, k;
    if (g_sigdone) return g_sigmiss;
    g_sigmiss = 0;
    w = (Work *)VirtualAlloc(NULL, sizeof(Work) * SIG_N + sizeof(int) * 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!w) return SIG_N;
    head = (int *)(w + SIG_N);
    for (i = 0; i < 65536; i++) head[i] = -1;
    for (i = 0; i < SIG_N; i++) {
        uint16_t h;
        w[i].len = sig_parse(g_sigrows[i].pat, w[i].b, w[i].m);
        h = *(uint16_t *)(w[i].b + g_sigrows[i].anchor);
        w[i].next = head[h]; head[h] = i;
    }
    for (j = 0; j < nt->FileHeader.NumberOfSections; j++) {
        uint8_t *p = base + sec[j].VirtualAddress, *q, *e;
        int exec = (sec[j].Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
        uint32_t n = sec[j].Misc.VirtualSize ? sec[j].Misc.VirtualSize : sec[j].SizeOfRawData;
        MEMORY_BASIC_INFORMATION mi;
        /* 読める所だけ、つながった区画ごとに見る */
        for (q = p; q < p + n; q = e) {
            uint8_t *s;
            if (!VirtualQuery(q, &mi, sizeof mi)) break;
            e = (uint8_t *)mi.BaseAddress + mi.RegionSize;
            if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) continue;
            /* 隣の読める区画とつなげる（途中だけ保護が違うことがある） */
            while (e < p + n && VirtualQuery(e, &mi, sizeof mi) && mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                e = (uint8_t *)mi.BaseAddress + mi.RegionSize;
            if (e > p + n) e = p + n;
            for (s = q; s + 1 < e; s++) {
                for (i = head[*(uint16_t *)s]; i >= 0; i = w[i].next) {
                    uint8_t *t = s - g_sigrows[i].anchor;
                    if ((g_sigrows[i].kind != 3) != exec || w[i].hits > 1) continue;
                    if (t < q || t + w[i].len > e) continue;
                    for (k = 0; k < w[i].len; k++) if ((t[k] ^ w[i].b[k]) & w[i].m[k]) break;
                    if (k == w[i].len) { w[i].hits++; w[i].at = t; }
                }
            }
        }
    }
    for (i = 0; i < SIG_N; i = j) {      /* 同じ目印の行（候補）はまとまっている */
        uintptr_t v = 0; int bad = 0;
        for (j = i; j < SIG_N && g_sigrows[j].key == g_sigrows[i].key; j++) {
            uint8_t *t = w[j].at + g_sigrows[j].off; uintptr_t x;
            if (w[j].hits != 1) continue;
            x = g_sigrows[j].kind == 1 ? (uintptr_t)*(uint32_t *)t : g_sigrows[j].kind == 2 ? (uintptr_t)(t + 4 + *(int32_t *)t) : (uintptr_t)t;
            x += g_sigrows[j].add;
            if (v && v != x) bad = 1;
            v = x;
        }
        if (bad) v = 0;
        if (!v) g_sigmiss++;
        for (k = i; k < j; k++) g_sigval[k] = v;
    }
    VirtualFree(w, 0, MEM_RELEASE);
    g_sigdone = 1;
    return g_sigmiss;
}

uintptr_t sig_va(uint32_t key)
{
    int lo = 0, hi = SIG_N - 1;
    if (!g_sigdone) sig_init();
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (g_sigrows[m].key == key) return g_sigval[m];
        if (g_sigrows[m].key < key) lo = m + 1; else hi = m - 1;
    }
    return 0;
}

uint32_t sig_missing(int n)
{
    int i;
    for (i = 0; i < SIG_N; i++)
        if (!g_sigval[i] && (!i || g_sigrows[i - 1].key != g_sigrows[i].key) && !n--) return g_sigrows[i].key;
    return 0;
}
#endif
