#pragma once
#include <windows.h>

#ifdef MM8JP_TEST  /* 記録は試験版だけ。配布版では何もしない */
void jlog(const char *fmt, ...);
#else
#define jlog(...) ((void)0)
#endif
void *patch_iat(const char *dll, const char *func, void *repl);
void *patch_iat_mod(HMODULE mod, const char *dll, const char *func, void *repl);
void hook_jmp(DWORD addr, void *fn);
void patch_bytes(DWORD addr, const void *bytes, int n);

void jp_init(void);
#ifdef MM8JP_TEST  /* 試験版だけ（testmode.c） */
void test_init(void);
void test_late_init(void);
extern int g_test_mode;
#endif
void text_init(const char *gamedir);
void text_late_init(void);
void item_init(void);

/* 本体の中の番地。sigs.h の型で実行時に探して入れる（GOG 版 MM8-Rel.exe と、GrayFace パッチの mm8.exe のどちらでも）。
   並びは mm8jp.c の game_ok() の key と同じ */
typedef struct {
    /* 字体の関数 */
    DWORD GetLineWidth, CalcTextHeight, CalcTextHeight2, GetPageTop, FitText, FitTwoFont,
          DrawTextInRect, DrawText, DrawTextLineToBuff, DrawTextLine;
    DWORD R_DrawText, R_DrawTextAlpha, CharToBuff;
    DWORD FitBuf, CurColor, Render;
    /* 文の読み込み */
    DWORD LoadCompressed, LoadToBuf, RetFromLoadToBuf;
    DWORD GameAlloc, GameFree, GameMalloc, Heap;
    /* 品物の名前 */
    DWORD ItemName, EnchStd, EnchSpc;
    /* 本体の中の文（訳のデータは GOG 版の番地で持つ） */
    DWORD card_table;                   /* アルカメイジのカード表 */
    DWORD ptr_this[11];                 /* 命令の中の文の番地 */
    /* 試験用 */
    DWORD MenuFlag, MouseRec, DbgVal;
    /* GrayFace: 本体の始まり（WinMain）。0 なら使わない */
    DWORD WinMain;
    const char *name;
} Addrs;

extern const Addrs *A;
extern const DWORD g_ptr_gog[11];     /* 訳のデータの @ptr の鍵（GOG 版での番地。ptr_this と同じ並び） */
#define CARD_TABLE_GOG 0x4f2218
#define CARD_TABLE_SIZE (102 * 0x6c)
