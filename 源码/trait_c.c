/* ===========================================================================
 * trait_c.c — TRAIT 3.0 引擎（C11，单文件，仅 libc + Windows CRT，无宿主）
 *
 * 语义以 trait/trait.py 与 trait/README.md 为准：
 *   动词后置语句 · 精确分数 · 码点文本 · 可变表 · 字节序字典
 *   19 个内置动词 · 13 个宿主动词（**全部 C 原生实现，不注入宿主**）
 *   Faute{code,lieu,trace} · 模块栈机语义 · 循环 200 万 / 递归 400 层护栏
 *
 * 交互方式（都在 main 里）：
 *   trait.exe --help | --version
 *   trait.exe test [tests.json]
 *   trait.exe run  <file.tra> [JSON]
 *   trait.exe call <file.tra> <fn> [JSON ...]
 *   trait.exe ast   <file.tra>
 *   trait.exe tokens <file.tra>
 *   trait.exe -e "<source>"
 *   <stdin> | trait.exe -            （从标准输入读源码）
 *   trait.exe repl
 *   trait.exe --server [--store <path>] [--root <dir>]
 *
 * 存储：--store 指定的单个 JSON 文件 {集合: [记录…]}，写后原子落盘。
 * ======================================================================== */
#define _CRT_SECURE_NO_WARNINGS
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

typedef long long i64;
typedef unsigned long long u64;

/* __int128 兼容层：MSVC 没有 __int128，用 long double 兜底（只用于中间量比较） */
#if defined(__SIZEOF_INT128__)
typedef __int128 i128t;
#define HAS_I128 1
#else
typedef long double i128t;
#define HAS_I128 0
#endif

static i128t to_i128(i64 v) { return (i128t)v; }


/* ------------------------------------------------------------------ */
/* 分配：进程级解释器，单文件实现，不逐值释放（规模可控）。            */
/* ------------------------------------------------------------------ */
static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) { fputs("trait: out of memory\n", stderr); exit(70); }
    return p;
}

static void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n ? n : 1);
    if (!q) { fputs("trait: out of memory\n", stderr); exit(70); }
    return q;
}

static void *xcalloc(size_t n, size_t m)
{
    void *p = xmalloc(n * m + 1);
    memset(p, 0, n * m + 1);
    return p;
}

static char *xstrdup(const char *s)
{
    size_t n = s ? strlen(s) : 0;
    char *p = (char *)xmalloc(n + 1);
    if (n) memcpy(p, s, n);
    p[n] = 0;
    return p;
}

static char *xstrndup(const char *s, size_t n)
{
    char *p = (char *)xmalloc(n + 1);
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

/* ------------------------------------------------------------------ */
/* 动态缓冲（字符串拼接用）                                            */
/* ------------------------------------------------------------------ */
typedef struct {
    char *p;
    size_t n, cap;
} Sb;

static void sb_ini(Sb *b)
{
    b->p = NULL;
    b->n = 0;
    b->cap = 0;
}

static void sb_grow(Sb *b, size_t need)
{
    if (b->n + need + 1 <= b->cap) return;
    size_t cap = b->cap ? b->cap : 64;
    while (cap < b->n + need + 1) cap *= 2;
    b->p = (char *)xrealloc(b->p, cap);
    b->cap = cap;
}

static void sb_addn(Sb *b, const char *s, size_t n)
{
    if (n == 0) return;
    sb_grow(b, n);
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}

static void sb_adds(Sb *b, const char *s)
{
    if (s) sb_addn(b, s, strlen(s));
}

static void sb_addc(Sb *b, char c)
{
    sb_addn(b, &c, 1);
}

static void sb_addf(Sb *b, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n < sizeof tmp) {
        sb_addn(b, tmp, (size_t)n);
        return;
    }
    char *big = (char *)xmalloc((size_t)n + 1);
    va_start(ap, fmt);
    vsnprintf(big, (size_t)n + 1, fmt, ap);
    va_end(ap);
    sb_addn(b, big, (size_t)n);
    free(big);
}

static char *sb_take(Sb *b)
{
    if (!b->p) return xstrdup("");
    char *p = b->p;
    b->p = NULL;
    b->n = b->cap = 0;
    return p;
}

/* ------------------------------------------------------------------ */
/* UTF-8：按码点遍历（文本下标/切片按码点，mesure 给字节数）           */
/* ------------------------------------------------------------------ */
static int utf8_len(unsigned char c)
{
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

/* 字节偏移 → 第 k 个码点的字节偏移；k<0 从尾部数；越界返回 -1 */
static long utf8_off(const char *s, size_t n, long k)
{
    if (!s) return -1;
    if (k < 0) {
        long total = 0;
        size_t i = 0;
        while (i < n) { i += (size_t)utf8_len((unsigned char)s[i]); total++; }
        k = total + k;
        if (k < 0) return -1;
    }
    size_t i = 0;
    long c = 0;
    while (i < n && c < k) { i += (size_t)utf8_len((unsigned char)s[i]); c++; }
    if (c < k) return -1;
    return (long)i;
}

static long utf8_count(const char *s, size_t n)
{
    long c = 0;
    size_t i = 0;
    while (i < n) { i += (size_t)utf8_len((unsigned char)s[i]); c++; }
    return c;
}

/* 第 k 个码点的字节长度（不含则 0） */
static int utf8_at(const char *s, size_t n, long k, const char **out)
{
    long off = utf8_off(s, n, k);
    if (off < 0 || (size_t)off >= n) return 0;
    int L = utf8_len((unsigned char)s[off]);
    if (out) *out = s + off;
    return L;
}


/* ================================================================== */
/* 值                                                                  */
/* ================================================================== */
typedef enum {
    V_NUL = 0, V_BOOL, V_INT, V_FRAC, V_TEXT, V_LIST, V_DICT, V_FUN
} VKind;

typedef struct Val Val;
typedef struct Fun Fun;
typedef struct Node Node;
typedef struct Scope Scope;
typedef struct Interp Interp;

struct Val {
    VKind k;
    union {
        int b;
        i64 i;                                  /* V_INT */
        struct { i64 n, d; } f;                 /* V_FRAC：d>0 已约分 */
        struct { char *p; size_t n; } s;        /* V_TEXT：UTF-8 字节 */
        struct { Val **v; long n, cap; } l;     /* V_LIST */
        struct { char **k; Val **v; long n, cap, sorted; } d;  /* V_DICT */
        Fun *fn;
    } u;
};

/* 静态单例：真、假、空（避免到处分配） */
static Val V_TRUE, V_FALSE, V_NIL;
static int g_init = 0;

static void val_init(void)
{
    if (g_init) return;
    V_TRUE.k = V_BOOL; V_TRUE.u.b = 1;
    V_FALSE.k = V_BOOL; V_FALSE.u.b = 0;
    V_NIL.k = V_NUL;
    g_init = 1;
}

static Val *v_bool(int b) { return b ? &V_TRUE : &V_FALSE; }
static Val *v_nil(void) { return &V_NIL; }

static Val *v_new(VKind k)
{
    Val *v = (Val *)xcalloc(1, sizeof(Val));
    v->k = k;
    return v;
}

static Val *v_int(i64 i)
{
    Val *v = v_new(V_INT);
    v->u.i = i;
    return v;
}

static i64 gcd64(i64 a, i64 b)
{
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    while (b) { i64 t = a % b; a = b; b = t; }
    return a ? a : 1;
}

/* 造分数：自动约分，分母为 1 退化为 Entier */
static Val *v_frac(i64 n, i64 d)
{
    if (d == 0) { return NULL; }
    if (d < 0) { n = -n; d = -d; }
    i64 g = gcd64(n, d);
    if (g > 1) { n /= g; d /= g; }
    if (d == 1) return v_int(n);
    Val *v = v_new(V_FRAC);
    v->u.f.n = n;
    v->u.f.d = d;
    return v;
}

static Val *v_textn(const char *s, size_t n)
{
    Val *v = v_new(V_TEXT);
    v->u.s.p = xstrndup(s ? s : "", n);
    v->u.s.n = n;
    return v;
}

static Val *v_text(const char *s) { return v_textn(s ? s : "", s ? strlen(s) : 0); }

static Val *v_list(void)
{
    Val *v = v_new(V_LIST);
    return v;
}

static Val *v_dict(void)
{
    Val *v = v_new(V_DICT);
    return v;
}

static void list_push(Val *xs, Val *x)
{
    if (xs->u.l.n + 1 > xs->u.l.cap) {
        long cap = xs->u.l.cap ? xs->u.l.cap * 2 : 8;
        xs->u.l.v = (Val **)xrealloc(xs->u.l.v, (size_t)cap * sizeof(Val *));
        xs->u.l.cap = cap;
    }
    xs->u.l.v[xs->u.l.n++] = x;
}

/* 字典：按 UTF-8 字节序保持有序（插入即排序用，查找二分） */
static long dict_find(Val *d, const char *k)
{
    long lo = 0, hi = d->u.d.n - 1;
    while (lo <= hi) {
        long mid = (lo + hi) / 2;
        int c = strcmp(d->u.d.k[mid], k);
        if (c == 0) return mid;
        if (c < 0) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

static void dict_put(Val *d, const char *k, Val *v)
{
    long at = dict_find(d, k);
    if (at >= 0) { d->u.d.v[at] = v; return; }
    if (d->u.d.n + 1 > d->u.d.cap) {
        long cap = d->u.d.cap ? d->u.d.cap * 2 : 8;
        d->u.d.k = (char **)xrealloc(d->u.d.k, (size_t)cap * sizeof(char *));
        d->u.d.v = (Val **)xrealloc(d->u.d.v, (size_t)cap * sizeof(Val *));
        for (long z = d->u.d.cap; z < cap; z++) { d->u.d.k[z] = NULL; d->u.d.v[z] = NULL; }
        d->u.d.cap = cap;
    }
    long i = d->u.d.n;
    while (i > 0 && d->u.d.k[i - 1] && strcmp(d->u.d.k[i - 1], k) > 0) {
        d->u.d.k[i] = d->u.d.k[i - 1];
        d->u.d.v[i] = d->u.d.v[i - 1];
        i--;
    }
    d->u.d.k[i] = xstrdup(k);
    d->u.d.v[i] = v;
    d->u.d.n++;
}

static void dict_del(Val *d, const char *k)
{
    long at = dict_find(d, k);
    if (at < 0) return;
    for (long i = at; i + 1 < d->u.d.n; i++) {
        d->u.d.k[i] = d->u.d.k[i + 1];
        d->u.d.v[i] = d->u.d.v[i + 1];
    }
    d->u.d.n--;
}

/* ================================================================== */
/* 错误                                                                */
/* ================================================================== */
/* 解释器上下文的动词栈（定义见后面的 Ctx；这里先给出外部声明） */
typedef struct CtxTrace {
    int trace_n;
    char trace[32][96];
} CtxTrace;
static CtxTrace g_trace;

/* ================================================================== */
/* 错误（续）                                                          */
/* ================================================================== */
typedef struct {
    const char *code;
    char lieu[32];
    char trace[8][64];
    int ntrace;
    char message[512];
} Faute;

static Faute g_err;
static int g_err_set = 0;

/* 词法/语法期的「当前记号位置」；err_set 拿不到位置时用它 */
static char g_lieu[32] = "0:0";

/* 动词栈（定义见后） */
static void ctx_trace_push(const char *name);
static void ctx_trace_pop(void);

static void lieu_set(int line, int col)
{
    snprintf(g_lieu, sizeof g_lieu, "%d:%d", line, col);
}

static void err_set(const char *code, const char *lieu, const char *fmt, ...)
{
    if (!lieu || !*lieu || !strcmp(lieu, "0:0")) lieu = g_lieu;
    if (g_err.ntrace == 0) {
        /* 错误发生时的动词调用栈（由外到内，最多 5 层） */
        /* 与参考实现一致：取**最近 5 个**（最内层），按由外到内排列 */
        int from = g_trace.trace_n > 5 ? g_trace.trace_n - 5 : 0;
        for (int i = from; i < g_trace.trace_n; i++) {
            snprintf(g_err.trace[g_err.ntrace], sizeof g_err.trace[0], "%s", g_trace.trace[i]);
            g_err.ntrace++;
        }
    }
    g_err.code = code;
    snprintf(g_err.lieu, sizeof g_err.lieu, "%s", lieu ? lieu : "0:0");
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_err.message, sizeof g_err.message, fmt, ap);
    va_end(ap);
    g_err_set = 1;
}

static void err_trace_push(const char *name)
{
    if (g_err.ntrace < 5 && name && *name) {
        snprintf(g_err.trace[g_err.ntrace], sizeof g_err.trace[0], "%s", name);
        g_err.ntrace++;
    }
}

static void err_clear(void)
{
    g_err_set = 0;
    g_err.ntrace = 0;
    g_err.code = NULL;
    g_err.lieu[0] = 0;
    g_err.message[0] = 0;
}

/* ================================================================== */
/* 数值工具                                                            */
/* ================================================================== */
static int is_num(Val *v) { return v && (v->k == V_INT || v->k == V_FRAC); }
static int is_int(Val *v) { return v && v->k == V_INT; }
static int truthy(Val *v);

#define MAX_I64 9223372036854775807LL
#define MIN_I64 (-MAX_I64 - 1)

static int overflow_add(i64 a, i64 b, i64 *r)
{
    if ((b > 0 && a > MAX_I64 - b) || (b < 0 && a < MIN_I64 - b)) return 1;
    *r = a + b;
    return 0;
}

static int overflow_mul(i64 a, i64 b, i64 *r)
{
    if (a == 0 || b == 0) { *r = 0; return 0; }
    long long rr = (long long)a * (long long)b;
    if (a == -1 && b == MIN_I64) return 1;
    if (b == -1 && a == MIN_I64) return 1;
    *r = rr;
    return (a != 0 && rr / a != b);
}

static void frac_parts(Val *v, i64 *n, i64 *d)
{
    if (v->k == V_INT) { *n = v->u.i; *d = 1; }
    else { *n = v->u.f.n; *d = v->u.f.d; }
}

/* 数值转文本：有限小数写小数，否则 p/q */
static char *num_to_text(Val *v)
{
    if (v->k == V_INT) {
        char *p = (char *)xmalloc(24);
        snprintf(p, 24, "%lld", v->u.i);
        return p;
    }
    i64 num = v->u.f.n, den = v->u.f.d;
    i64 a = 0, b = 0, dd = den;
    while (dd % 2 == 0) { dd /= 2; a++; }
    while (dd % 5 == 0) { dd /= 5; b++; }
    if (dd != 1) {
        char *p = (char *)xmalloc(48);
        snprintf(p, 48, "%lld/%lld", num, den);
        return p;
    }
    i64 k = a > b ? a : b;
    if (k == 0) {
        char *p = (char *)xmalloc(24);
        snprintf(p, 24, "%lld", num);
        return p;
    }
    /* echelle = num * 10^k / den（k ≤ 18，用 long double 保底 + 整数乘法分步） */
    i64 echelle = num;
    for (i64 i = 0; i < k; i++) {
        i64 t;
        if (overflow_mul(echelle, 10, &t)) { t = echelle; }
        echelle = t;
    }
    echelle = echelle / den;
    int neg = echelle < 0;
    if (neg) echelle = -echelle;
    char digits[40];
    snprintf(digits, sizeof digits, "%lld", echelle);
    int len = (int)strlen(digits);
    int kk = (int)k;
    if (len <= kk) {
        char pad[48];
        int zeros = kk - len + 1;
        int i;
        for (i = 0; i < zeros; i++) pad[i] = '0';
        memcpy(pad + zeros, digits, (size_t)len);
        pad[zeros + len] = 0;
        memcpy(digits, pad, (size_t)(zeros + len + 1));
        len = zeros + len;
    }
    char *out = (char *)xmalloc((size_t)len + 4);
    int n = 0;
    if (neg) out[n++] = '-';
    memcpy(out + n, digits, (size_t)(len - kk));
    n += len - kk;
    out[n++] = '.';
    memcpy(out + n, digits + (len - kk), (size_t)kk);
    n += kk;
    out[n] = 0;
    /* 去掉尾部 .0 */
    if (n >= 2 && out[n - 1] == '0' && out[n - 2] == '.') out[n - 2] = 0;
    return out;
}


/* ================================================================== */
/* JSON：语言值 ↔ JSON 文本                                            */
/* ================================================================== */
static void json_escape(Sb *b, const char *s, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"': sb_adds(b, "\\\""); break;
        case '\\': sb_adds(b, "\\\\"); break;
        case '\n': sb_adds(b, "\\n"); break;
        case '\t': sb_adds(b, "\\t"); break;
        case '\r': sb_adds(b, "\\r"); break;
        case '\b': sb_adds(b, "\\b"); break;
        case '\f': sb_adds(b, "\\f"); break;
        default:
            if (c < 0x20) sb_addf(b, "\\u%04x", c);
            else sb_addc(b, (char)c);
        }
    }
}

static void json_val(Sb *b, Val *v);

static void json_val(Sb *b, Val *v)
{
    if (!v) { sb_adds(b, "null"); return; }
    switch (v->k) {
    case V_NUL: sb_adds(b, "null"); break;
    case V_BOOL: sb_adds(b, v->u.b ? "true" : "false"); break;
    case V_INT: sb_addf(b, "%lld", v->u.i); break;
    case V_FRAC: {
        char *t = num_to_text(v);
        /* 有限小数写数字，否则写字符串 */
        if (strchr(t, '/')) { sb_addc(b, '"'); sb_adds(b, t); sb_addc(b, '"'); }
        else sb_adds(b, t);
        free(t);
        break;
    }
    case V_TEXT:
        sb_addc(b, '"');
        json_escape(b, v->u.s.p, v->u.s.n);
        sb_addc(b, '"');
        break;
    case V_LIST:
        sb_addc(b, '[');
        for (long i = 0; i < v->u.l.n; i++) {
            if (i) sb_addc(b, ',');
            json_val(b, v->u.l.v[i]);
        }
        sb_addc(b, ']');
        break;
    case V_DICT:
        sb_addc(b, '{');
        for (long i = 0; i < v->u.d.n; i++) {
            if (i) sb_addc(b, ',');
            sb_addc(b, '"');
            json_escape(b, v->u.d.k[i], strlen(v->u.d.k[i]));
            sb_adds(b, "\":");
            json_val(b, v->u.d.v[i]);
        }
        sb_addc(b, '}');
        break;
    case V_FUN: sb_adds(b, "\"FONCTION\""); break;
    }
}

static char *json_string(Val *v)
{
    Sb b;
    sb_ini(&b);
    json_val(&b, v);
    return sb_take(&b);
}


/* forward: 函数名（struct Fun 定义在后面） */
static const char *fun_name(Fun *f);

/* 文本表示（affiche 用） */
static char *text_of(Val *v)
{
    if (!v || v->k == V_NUL) return xstrdup("NÉANT");
    if (v->k == V_BOOL) return xstrdup(v->u.b ? "VRAI" : "FAUX");
    if (v->k == V_INT || v->k == V_FRAC) return num_to_text(v);
    if (v->k == V_TEXT) return xstrndup(v->u.s.p, v->u.s.n);
    if (v->k == V_FUN) {
        Sb b; sb_ini(&b);
        sb_adds(&b, "<Fonction ");
        sb_adds(&b, fun_name(v->u.fn));
        sb_adds(&b, ">");
        return sb_take(&b);
    }
    return json_string(v);
}

/* ------------------------------------------------------------------ */
/* JSON 解析                                                          */
/* ------------------------------------------------------------------ */
typedef struct { const char *p; int ok; } Jp;

static void jp_ws(Jp *j)
{
    while (*j->p && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r')) j->p++;
}

static Val *jp_val(Jp *j);

static int jp_hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void utf8_put(Sb *b, unsigned cp)
{
    if (cp < 0x80) sb_addc(b, (char)cp);
    else if (cp < 0x800) {
        sb_addc(b, (char)(0xC0 | (cp >> 6)));
        sb_addc(b, (char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        sb_addc(b, (char)(0xE0 | (cp >> 12)));
        sb_addc(b, (char)(0x80 | ((cp >> 6) & 0x3F)));
        sb_addc(b, (char)(0x80 | (cp & 0x3F)));
    } else {
        sb_addc(b, (char)(0xF0 | (cp >> 18)));
        sb_addc(b, (char)(0x80 | ((cp >> 12) & 0x3F)));
        sb_addc(b, (char)(0x80 | ((cp >> 6) & 0x3F)));
        sb_addc(b, (char)(0x80 | (cp & 0x3F)));
    }
}

static Val *jp_str(Jp *j)
{
    if (*j->p != '"') { j->ok = 0; return v_text(""); }
    j->p++;
    Sb b;
    sb_ini(&b);
    while (*j->p && *j->p != '"') {
        if (*j->p == '\\') {
            j->p++;
            switch (*j->p) {
            case 'n': sb_addc(&b, '\n'); j->p++; break;
            case 't': sb_addc(&b, '\t'); j->p++; break;
            case 'r': sb_addc(&b, '\r'); j->p++; break;
            case 'b': sb_addc(&b, '\b'); j->p++; break;
            case 'f': sb_addc(&b, '\f'); j->p++; break;
            case '/': sb_addc(&b, '/'); j->p++; break;
            case '\\': sb_addc(&b, '\\'); j->p++; break;
            case '"': sb_addc(&b, '"'); j->p++; break;
            case 'u': {
                j->p++;
                unsigned cp = 0;
                for (int i = 0; i < 4; i++) {
                    int h = jp_hex(*j->p);
                    if (h < 0) { j->ok = 0; break; }
                    cp = cp * 16 + (unsigned)h;
                    j->p++;
                }
                if (cp >= 0xD800 && cp <= 0xDBFF && j->p[0] == '\\' && j->p[1] == 'u') {
                    j->p += 2;
                    unsigned lo = 0;
                    for (int i = 0; i < 4; i++) {
                        int h = jp_hex(*j->p);
                        if (h < 0) { j->ok = 0; break; }
                        lo = lo * 16 + (unsigned)h;
                        j->p++;
                    }
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8_put(&b, cp);
                break;
            }
            default: j->ok = 0; break;
            }
            continue;
        }
        sb_addc(&b, *j->p);
        j->p++;
    }
    if (*j->p == '"') j->p++;
    else j->ok = 0;
    size_t n = b.n;
    char *s = sb_take(&b);
    Val *v = v_textn(s, n);
    free(s);
    return v;
}

/* 上面返回的其实是 Val*（伪装成 char*），下面统一走 Val* 接口 */
static Val *jp_val(Jp *j)
{
    jp_ws(j);
    char c = *j->p;
    if (c == '{') {
        j->p++;
        Val *d = v_dict();
        jp_ws(j);
        if (*j->p == '}') { j->p++; return d; }
        for (;;) {
            jp_ws(j);
            Val *kv = jp_str(j);
            if (!j->ok) return d;
            jp_ws(j);
            if (*j->p != ':') { j->ok = 0; return d; }
            j->p++;
            Val *vv = jp_val(j);
            dict_put(d, kv->u.s.p, vv);
            jp_ws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == '}') { j->p++; break; }
            j->ok = 0;
            break;
        }
        return d;
    }
    if (c == '[') {
        j->p++;
        Val *xs = v_list();
        jp_ws(j);
        if (*j->p == ']') { j->p++; return xs; }
        for (;;) {
            list_push(xs, jp_val(j));
            jp_ws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == ']') { j->p++; break; }
            j->ok = 0;
            break;
        }
        return xs;
    }
    if (c == '"') {
        return jp_str(j);
    }
    if (!strncmp(j->p, "null", 4)) { j->p += 4; return v_nil(); }
    if (!strncmp(j->p, "true", 4)) { j->p += 4; return v_bool(1); }
    if (!strncmp(j->p, "false", 5)) { j->p += 5; return v_bool(0); }
    if (c == '-' || (c >= '0' && c <= '9')) {
        const char *st = j->p;
        if (*j->p == '-') j->p++;
        while (*j->p >= '0' && *j->p <= '9') j->p++;
        int isf = 0;
        if (*j->p == '.') { isf = 1; j->p++; while (*j->p >= '0' && *j->p <= '9') j->p++; }
        if (*j->p == 'e' || *j->p == 'E') {
            isf = 1;
            j->p++;
            if (*j->p == '+' || *j->p == '-') j->p++;
            while (*j->p >= '0' && *j->p <= '9') j->p++;
        }
        char *lit = xstrndup(st, (size_t)(j->p - st));
        if (!isf) {
            errno = 0;
            i64 n = strtoll(lit, NULL, 10);
            free(lit);
            return v_int(n);
        }
        /* 小数 → 精确分数（按十进制位数展开，与 Python 引擎一致） */
        char *dot = strchr(lit, '.');
        char *exp = strchr(lit, 'e');
        if (!exp) exp = strchr(lit, 'E');
        int e = 0;
        if (exp) { e = atoi(exp + 1); *exp = 0; }
        i64 num = 0, den = 1;
        int neg = 0;
        char *s2 = lit;
        if (*s2 == '-') { neg = 1; s2++; }
        for (char *q = s2; *q; q++) {
            if (*q == '.') continue;
            num = num * 10 + (*q - '0');
            if (dot && q > dot) den *= 10;
        }
        if (neg) num = -num;
        for (int i = 0; i < e; i++) {
            if (overflow_mul(num, 10, &num)) break;
        }
        for (int i = 0; i > e; i--) den *= 10;
        free(lit);
        Val *fr = v_frac(num, den);
        return fr ? fr : v_int(0);
    }
    j->ok = 0;
    return v_nil();
}

static Val *json_parse(const char *s)
{
    Jp j;
    j.p = s ? s : "";
    j.ok = 1;
    Val *v = jp_val(&j);
    return j.ok ? v : v_nil();
}



/* Windows 没有 getline：自己实现一个（POSIX 语义） */
#ifdef _WIN32
#if !defined(_SSIZE_T_DEFINED) && !defined(__ssize_t_defined)
typedef long long ssize_t;
#define _SSIZE_T_DEFINED 1
#endif
static ssize_t trait_getline(char **lineptr, size_t *n, FILE *stream)
{
    if (!*lineptr) { *n = 256; *lineptr = (char *)xmalloc(*n); }
    size_t len = 0;
    int c;
    if (!lineptr || !n || !stream) return -1;
    while ((c = fgetc(stream)) != EOF) {
        if (len + 1 >= *n) {
            *n *= 2;
            *lineptr = (char *)xrealloc(*lineptr, *n);
        }
        (*lineptr)[len++] = (char)c;
        if (c == '\n') break;
    }
    if (len == 0 && c == EOF) return -1;
    (*lineptr)[len] = 0;
    return (ssize_t)len;
}
#define getline trait_getline
#endif

/* ================================================================== */
/* 词法                                                                */
/* ================================================================== */
typedef enum {
    T_PUNCT = 1, T_SYM, T_MOT, T_NOMBRE, T_TEXTE, T_FIN
} TKind;

typedef struct {
    TKind k;
    char *s;          /* 词/文本/数字字面量/符号 */
    i64 n;            /* 数字字面量的整数值 */
    i64 fn, fd;       /* 数字字面量的分数值（fd=1 表示整数） */
    int over;         /* 整数字面量越 64 位 */
    int line, col;
} Tok;

typedef struct {
    Tok *v;
    long n, cap;
} Toks;

static void tok_push(Toks *ts, Tok t)
{
    if (ts->n + 1 > ts->cap) {
        long cap = ts->cap ? ts->cap * 2 : 64;
        ts->v = (Tok *)xrealloc(ts->v, (size_t)cap * sizeof(Tok));
        ts->cap = cap;
    }
    ts->v[ts->n++] = t;
}

static int is_blank(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

/* 语句终止符：· ∙ ; —— 返回值是这个字符的**字节长度**（0 表示不是终止符） */
static int is_term(const char *s, size_t n, size_t i)
{
    if (i >= n) return 0;
    unsigned char c = (unsigned char)s[i];
    if (c == ';') return 1;
    if (c == 0xC2 && i + 1 < n && (unsigned char)s[i + 1] == 0xB7) return 2;  /* · U+00B7 */
    if (c == 0xE2 && i + 2 < n && (unsigned char)s[i + 1] == 0x88 &&
        (unsigned char)s[i + 2] == 0x99) return 3;                            /* ∙ U+2219 */
    return 0;
}

/* ⟦ E2 9F A6   ⟧ E2 9F A7 */
static int is_bloc_open(const char *s, size_t n, size_t i)
{
    return i + 2 < n && (unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x9F &&
           (unsigned char)s[i + 2] == 0xA6;
}

static int is_bloc_close(const char *s, size_t n, size_t i)
{
    return i + 2 < n && (unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x9F &&
           (unsigned char)s[i + 2] == 0xA7;
}

/* « C2 AB   » C2 BB （法文引号文本，与 "…" 等价） */
static int is_fr_open(const char *s, size_t n, size_t i)
{
    return i + 1 < n && (unsigned char)s[i] == 0xC2 && (unsigned char)s[i + 1] == 0xAB;
}

static int is_fr_close(const char *s, size_t n, size_t i)
{
    return i + 1 < n && (unsigned char)s[i] == 0xC2 && (unsigned char)s[i + 1] == 0xBB;
}

/* 「 E3 80 8C  」 E3 80 8D （中文引号文本） */
static int is_cn_open(const char *s, size_t n, size_t i)
{
    return i + 2 < n && (unsigned char)s[i] == 0xE3 && (unsigned char)s[i + 1] == 0x80 &&
           (unsigned char)s[i + 2] == 0x8C;
}

static int is_cn_close(const char *s, size_t n, size_t i)
{
    return i + 2 < n && (unsigned char)s[i] == 0xE3 && (unsigned char)s[i + 1] == 0x80 &&
           (unsigned char)s[i + 2] == 0x8D;
}

/* 这个位置是不是「多字节标点」的开头（标识符扫描必须在此断开） */
static int is_multi_punct(const char *s, size_t n, size_t i)
{
    if (is_term(s, n, i)) return 1;
    if (is_bloc_open(s, n, i)) return 1;
    if (is_bloc_close(s, n, i)) return 1;
    if (is_cn_open(s, n, i)) return 1;
    if (is_cn_close(s, n, i)) return 1;
    if (is_fr_open(s, n, i)) return 1;
    if (is_fr_close(s, n, i)) return 1;
    if (i + 1 < n && (unsigned char)s[i] == 0xC2 && (unsigned char)s[i + 1] == 0xBB) return 1;  /* » */
    if (i + 2 < n && (unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x80 &&
        (unsigned char)s[i + 2] == 0xBB) return 1;       /* ※ */
    return 0;
}


/* 花括号/方括号/圆括号/逗号/冒号/@/» */
static const char *PONCTS[] = {
    "(", ")", "[", "]", "{", "}", ",", ":", "@", "»", NULL
};

/* 标识符里允许的字节：ASCII 字母数字下划线 + 非 ASCII（>=0x80） */
static int is_word_byte(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c >= 0x80;
}

static int is_digit_byte(unsigned char c)
{
    return c >= '0' && c <= '9';
}

/* 词法主体：返回记号数组；出错时 err_set 后返回 NULL */
static Toks *lex(const char *src, long *out_n)
{
    Toks *ts = (Toks *)xcalloc(1, sizeof(Toks));
    size_t n = strlen(src);
    size_t i = 0;
    int line = 1, col = 1;

#define ADV() do { \
        if (i < n) { \
            if (src[i] == '\n') { line++; col = 1; } \
            else if (((unsigned char)src[i] & 0xC0) != 0x80) { col++; } \
            i++; \
        } \
    } while (0)

    while (i < n) {
        unsigned char c = (unsigned char)src[i];
        lieu_set(line, col);
        if (is_blank(c)) { ADV(); continue; }
        if (c == '#') {
            while (i < n && src[i] != '\n') ADV();
            continue;
        }
        if (c == 0xE2 && i + 2 < n && (unsigned char)src[i + 1] == 0x80 &&
            (unsigned char)src[i + 2] == 0xBB) {                        /* ※ 注释 */
            while (i < n && src[i] != '\n') ADV();
            continue;
        }
        int tl = line, tc = col;

        /* 块括号 ⟦ ⟧ */
        if (is_bloc_open(src, n, i)) {
            Tok t; memset(&t, 0, sizeof t);
            t.k = T_PUNCT; t.s = xstrdup("⟦"); t.line = tl; t.col = tc;
            tok_push(ts, t);
            i += 3; col += 1;
            continue;
        }
        if (is_bloc_close(src, n, i)) {
            Tok t; memset(&t, 0, sizeof t);
            t.k = T_PUNCT; t.s = xstrdup("⟧"); t.line = tl; t.col = tc;
            tok_push(ts, t);
            i += 3; col += 1;
            continue;
        }
        /* 语句终止符 · ∙ ; */
        {
            int T = is_term(src, n, i);
            if (T) {
                Tok t; memset(&t, 0, sizeof t);
                t.k = T_PUNCT;
                t.s = xstrdup(T == 3 ? "∙" : (T == 1 ? ";" : "·"));
                t.line = tl; t.col = tc;
                tok_push(ts, t);
                i += (size_t)T; col += 1;
                continue;
            }
        }
        /* 文本："…" */
        if (c == '"') {
            ADV();
            Sb b;
            sb_ini(&b);
            int closed = 0;
            while (i < n) {
                unsigned char ch = (unsigned char)src[i];
                if (ch == '\n') break;
                if (ch == '"') { ADV(); closed = 1; break; }
                if (ch == '\\') {
                    ADV();
                    if (i >= n) break;
                    char e = src[i];
                    switch (e) {
                    case 'n': sb_addc(&b, '\n'); break;
                    case 't': sb_addc(&b, '\t'); break;
                    case 'r': sb_addc(&b, '\r'); break;
                    case '"': sb_addc(&b, '"'); break;
                    case '\\': sb_addc(&b, '\\'); break;
                    case '\'': sb_addc(&b, '\''); break;
                    default: sb_addc(&b, e); break;
                    }
                    ADV();
                    continue;
                }
                sb_addc(&b, (char)ch);
                ADV();
            }
            if (!closed) {
                err_set("F02", "", "chaîne non fermée");
                free(ts->v);
                free(ts);
                return NULL;
            }
            {
                char *s = sb_take(&b);
                Tok t;
                memset(&t, 0, sizeof t);
                t.k = T_TEXTE;
                t.s = s;
                t.line = tl;
                t.col = tc;
                tok_push(ts, t);
            }
            continue;
        }
        /* 法文引号「…」 */
        if (is_fr_open(src, n, i)) {
            i += 2; col += 1;
            Sb b;
            sb_ini(&b);
            int closed = 0;
            while (i < n) {
                if (is_fr_close(src, n, i)) { i += 2; col += 1; closed = 1; break; }
                if (src[i] == '\n') break;
                sb_addc(&b, src[i]);
                ADV();
            }
            if (!closed) {
                err_set("F02", "", "chaîne non fermée");
                free(ts->v);
                free(ts);
                return NULL;
            }
            {
                char *s2 = sb_take(&b);
                Tok t;
                memset(&t, 0, sizeof t);
                t.k = T_TEXTE;
                t.s = s2;
                t.line = tl;
                t.col = tc;
                tok_push(ts, t);
            }
            continue;
        }
        /* 中文引号「…」 */
        if (is_cn_open(src, n, i)) {
            i += 3; col += 1;
            Sb b;
            sb_ini(&b);
            int closed = 0;
            while (i < n) {
                if (is_cn_close(src, n, i)) { i += 3; col += 1; closed = 1; break; }
                if (src[i] == '\n') break;
                sb_addc(&b, src[i]);
                ADV();
            }
            if (!closed) {
                err_set("F02", "", "chaîne non fermée");
                free(ts->v);
                free(ts);
                return NULL;
            }
            {
                char *s = sb_take(&b);
                Tok t;
                memset(&t, 0, sizeof t);
                t.k = T_TEXTE;
                t.s = s;
                t.line = tl;
                t.col = tc;
                tok_push(ts, t);
            }
            continue;
        }
        /* » (U+00BB)：取字段运算符 */
        if (c == 0xC2 && i + 1 < n && (unsigned char)src[i + 1] == 0xBB) {
            Tok t; memset(&t, 0, sizeof t);
            t.k = T_PUNCT; t.s = xstrdup("»"); t.line = tl; t.col = tc;
            tok_push(ts, t);
            i += 2; col += 1;
            continue;
        }
        /* 数字 */
        if (is_digit_byte(c)) {
            size_t st = i;
            int isf = 0;
            while (i < n && is_digit_byte((unsigned char)src[i])) ADV();
            if (i + 1 < n && src[i] == '.' && is_digit_byte((unsigned char)src[i + 1])) {
                isf = 1;
                ADV();
                while (i < n && is_digit_byte((unsigned char)src[i])) ADV();
            }
            char *lit = xstrndup(src + st, i - st);
            Tok t;
            memset(&t, 0, sizeof t);
            t.k = T_NOMBRE;
            t.s = lit;
            t.line = tl;
            t.col = tc;
            if (!isf) {
                errno = 0;
                long long v = strtoll(lit, NULL, 10);
                t.n = v;
                t.fn = v;
                t.fd = 1;
                if (errno == ERANGE) { t.over = 1; t.fn = 0; t.n = 0; }
            } else {
                char *dot = strchr(lit, '.');
                i64 num = 0, den = 1;
                for (char *q = lit; *q; q++) {
                    if (*q == '.') continue;
                    num = num * 10 + (*q - '0');
                    if (q > dot) den *= 10;
                }
                i64 g = gcd64(num, den);
                t.fn = num / g;
                t.fd = den / g;
            }
            tok_push(ts, t);
            continue;
        }
        /* 标识符 / 单词（允许内部 '-' 后接字母） */
        if (is_word_byte(c) && !is_digit_byte(c) && c != 0xC2) {
            size_t st = i;
            while (i < n) {
                unsigned char ch = (unsigned char)src[i];
                if (ch >= 0x80 && is_multi_punct(src, n, i)) break;
                if (ch == 0xC2) break;      /* U+0080–U+00BF：标点/符号，不是标识符 */
                if (is_word_byte(ch)) { ADV(); continue; }
                if (ch == '-' && i + 1 < n &&
                    (is_word_byte((unsigned char)src[i + 1]) &&
                     !is_digit_byte((unsigned char)src[i + 1]))) {
                    ADV();
                    continue;
                }
                break;
            }
            Tok t;
            memset(&t, 0, sizeof t);
            t.k = T_MOT;
            t.s = xstrndup(src + st, i - st);
            t.line = tl;
            t.col = tc;
            tok_push(ts, t);
            continue;
        }
        /* 标点 */
        {
            int hit = 0;
            for (int p = 0; PONCTS[p]; p++) {
                size_t L = strlen(PONCTS[p]);
                if (i + L <= n && !strncmp(src + i, PONCTS[p], L)) {
                    Tok t; memset(&t, 0, sizeof t);
                    t.k = T_PUNCT; t.s = xstrdup(PONCTS[p]); t.line = tl; t.col = tc;
                    tok_push(ts, t);
                    i += L; col += (int)L;
                    hit = 1;
                    break;
                }
            }
            if (hit) continue;
        }
        /* 符号 */
        {
            static const char *SYMS[] = { "**", "==", "!=", ">=", "<=",
                                          "+", "-", "*", "/", "%", ">", "<", NULL };
            int hit = 0;
            for (int p = 0; SYMS[p]; p++) {
                size_t L = strlen(SYMS[p]);
                if (i + L <= n && !strncmp(src + i, SYMS[p], L)) {
                    Tok t; memset(&t, 0, sizeof t);
                    t.k = T_SYM; t.s = xstrdup(SYMS[p]); t.line = tl; t.col = tc;
                    tok_push(ts, t);
                    i += L; col += (int)L;
                    hit = 1;
                    break;
                }
            }
            if (hit) continue;
        }
        err_set("F01", "", "caractère inconnu: 0x%02X", (unsigned)c);
        free(ts->v);
        free(ts);
        return NULL;
    }
    {
        Tok t; memset(&t, 0, sizeof t);
        t.k = T_FIN;
        t.s = xstrdup("");
        t.line = line;
        t.col = col;
        tok_push(ts, t);
        lieu_set(t.line, t.col);
    }
#undef ADV
    *out_n = ts->n;
    return ts;
}


/* ================================================================== */
/* 语法树                                                              */
/* ================================================================== */
typedef struct Items Items;
typedef struct At At;
typedef struct It It;
typedef struct Node Node;

struct Items { It **v; long n; };

/* 原子种类 */
enum {
    A_NOMBRE = 1, A_TEXTE, A_LITTERAL, A_NOM, A_GROUPE,
    A_TABLEAU, A_DICO, A_INDICE, A_CHAMP, A_UNAIRE
};

struct At {
    int kind;
    Val *val;                 /* 数字/文本/字面量 */
    char *name;               /* 变量名 */
    Items *items;             /* 括号组 */
    Items **elems; long nelems;              /* 表元素 */
    Items **keys, **vals; long nentries;     /* 字典条目 */
    At *base, *idx, *cle, *arg;
    char *uop;                /* 一元运算符 */
    char lieu[24];
};

struct It {
    int kind;                 /* 0 = 原子, 1 = 运算符 */
    char *op;
    At *at;
    char lieu[24];
};

enum { N_PHRASE = 0, N_COND };

struct Node {
    int kind;
    Items *items;
    char *verb;
    char **params; int nparams;
    char *var;
    Node **body; long nbody;
    char lieu[24];
    struct Branche { Items *cond; Node **body; long nbody; } *branches;
    long nbranches;
};

/* --- 保留字表 ------------------------------------------------------ */
static const char *VERBES_SIMPLES[] = {
    "vaut", "est", "devient", "affiche", "rends", "noie", "applique", NULL
};
static const char *VERBES_BLOC[] = {
    "si", "sinonsi", "sinon", "tantque", "pour-chaque", "prend", NULL
};
static const char *VERBES_BUILTIN[] = {
    "mesure", "en_texte", "en_nombre", "normalise", "bas", "haut",
    "découpe", "recoud", "contient", "clefs", "teneurs", "ajoute",
    "bribe", "bribe-écris", "trie", "trié", "somme", "champ", "json", NULL
};
static const char *HOSTES[] = {
    "carnet_lister", "carnet_compter", "carnet_lire", "carnet_ecrire",
    "carnet_fusionner", "carnet_retirer", "carnet_vider",
    "horloge_maintenant", "voix_dire", "voix_signaler",
    "atelier_evaluer", "atelier_lancer", "atelier_noms", NULL
};
static const char *LITTERAUX[] = {
    "VRAI", "vrai", "FAUX", "faux", "NÉANT", "néant", NULL
};
static const char *MOTS_BINAIRES[][2] = {
    { "plus", "+" }, { "moins", "-" }, { "fois", "*" }, { "sur", "/" },
    { "modulo", "%" }, { "puissance", "**" }, { "égal", "==" },
    { "différent", "!=" }, { "plus-grand-que", ">" }, { "plus-petit-que", "<" },
    { "au-moins", ">=" }, { "au-plus", "<=" }, { "et", "et" }, { "ou", "ou" },
    { NULL, NULL }
};

static int in_list(const char *s, const char **list)
{
    for (int i = 0; list[i]; i++) if (!strcmp(s, list[i])) return 1;
    return 0;
}

static int is_reserve(const char *s)
{
    return in_list(s, VERBES_SIMPLES) || in_list(s, VERBES_BLOC) ||
           in_list(s, VERBES_BUILTIN) || in_list(s, HOSTES) ||
           in_list(s, LITTERAUX) || !strcmp(s, "fin") ||
           !strcmp(s, "et") || !strcmp(s, "ou") || !strcmp(s, "non");
}

static int is_litteral(const char *s) { return in_list(s, LITTERAUX); }

static Val *litteral_val(const char *s)
{
    if (!strcmp(s, "VRAI") || !strcmp(s, "vrai")) return v_bool(1);
    if (!strcmp(s, "FAUX") || !strcmp(s, "faux")) return v_bool(0);
    return v_nil();
}

static int is_stop_punct(const char *s)
{
    return !strcmp(s, "·") || !strcmp(s, "∙") || !strcmp(s, ";") ||
           !strcmp(s, "⟦") || !strcmp(s, "⟧") || !strcmp(s, ")") ||
           !strcmp(s, "]") || !strcmp(s, "}") || !strcmp(s, ",") ||
           !strcmp(s, ":");
}

/* --- 解析器 -------------------------------------------------------- */
typedef struct {
    Toks *ts;
    long i;
} Ps;

static Tok *ps_pic(Ps *p, long k)
{
    long idx = p->i + k;
    if (idx >= p->ts->n) idx = p->ts->n - 1;
    if (idx < 0) idx = 0;
    return &p->ts->v[idx];
}

static Tok *ps_adv(Ps *p)
{
    Tok *t = ps_pic(p, 0);
    if (p->i < p->ts->n - 1) p->i++;
    {
        Tok *cur = ps_pic(p, 0);
        lieu_set(cur->line, cur->col);
    }
    return t;
}

static void ps_lieu(Ps *p, Tok *t, char *out)
{
    snprintf(out, 24, "%d:%d", t->line, t->col);
}

static int ps_is_punct(Ps *p, const char *s, long k)
{
    Tok *t = ps_pic(p, k);
    return t->k == T_PUNCT && !strcmp(t->s, s);
}

static int ps_stop_entete(Ps *p)
{
    Tok *j = ps_pic(p, 0);
    if (j->k == T_FIN) return 1;
    if (j->k == T_PUNCT &&
        (!strcmp(j->s, "·") || !strcmp(j->s, "∙") || !strcmp(j->s, ";") ||
         !strcmp(j->s, "⟦"))) return 1;
    /* 字面量（VRAI/FAUX/NÉANT）是值，不是语句动词 */
    if (j->k == T_MOT && is_litteral(j->s)) return 0;
    /* 二元 / 一元运算符词（et ou non plus moins …）也是值的位置，不是语句动词 */
    if (j->k == T_MOT) {
        for (int b = 0; MOTS_BINAIRES[b][0]; b++)
            if (!strcmp(j->s, MOTS_BINAIRES[b][0])) return 0;
        if (!strcmp(j->s, "non")) return 0;
    }
    if (j->k == T_MOT && is_reserve(j->s)) return 1;
    return 0;
}

static Items *parse_items(Ps *p, int is_stop_entete);
static Items *parse_items_simple(Ps *p);
static At *parse_value(Ps *p);
static Node **parse_bloc(Ps *p, long *out_n);
static Node *parse_phrase(Ps *p);

static It *it_new(int kind)
{
    It *it = (It *)xcalloc(1, sizeof(It));
    it->kind = kind;
    return it;
}

static void items_push(Items *xs, It *it)
{
    if (!xs) return;
    xs->v = (It **)xrealloc(xs->v, (size_t)(xs->n + 1) * sizeof(It *));
    xs->v[xs->n++] = it;
}

static Items *items_new(void)
{
    return (Items *)xcalloc(1, sizeof(Items));
}

static At *parse_primaire(Ps *p)
{
    Tok *j = ps_pic(p, 0);
    At *a;
    if (j->k == T_NOMBRE) {
        if (j->over) {
            char lieu[24];
            ps_lieu(p, j, lieu);
            err_set("F12", lieu, "entier hors du 64 bits");
            return NULL;
        }
        ps_adv(p);
        a = (At *)xcalloc(1, sizeof(At));
        a->kind = A_NOMBRE;
        if (j->fd == 1) a->val = v_int(j->fn);
        else a->val = v_frac(j->fn, j->fd);
        ps_lieu(p, j, a->lieu);
        return a;
    }
    if (j->k == T_TEXTE) {
        ps_adv(p);
        a = (At *)xcalloc(1, sizeof(At));
        a->kind = A_TEXTE;
        a->val = v_text(j->s);
        ps_lieu(p, j, a->lieu);
        return a;
    }
    if (j->k == T_MOT) {
        if (is_litteral(j->s)) {
            ps_adv(p);
            a = (At *)xcalloc(1, sizeof(At));
            a->kind = A_LITTERAL;
            a->val = litteral_val(j->s);
            ps_lieu(p, j, a->lieu);
            return a;
        }
        if (is_reserve(j->s)) {
            err_set("F05", "0:0", "mot réservé utilisé comme valeur: %s", j->s);
            return NULL;
        }
        ps_adv(p);
        a = (At *)xcalloc(1, sizeof(At));
        a->kind = A_NOM;
        a->name = xstrdup(j->s);
        ps_lieu(p, j, a->lieu);
        return a;
    }
    if (j->k == T_PUNCT && !strcmp(j->s, "(")) {
        ps_adv(p);
        Items *items = parse_items(p, 0);
        if (g_err_set) return NULL;
        if (!ps_is_punct(p, ")", 0)) {
            err_set("F05", "0:0", "attendu ')'");
            return NULL;
        }
        ps_adv(p);
        if (!items || items->n == 0) {
            char lieu[24];
            ps_lieu(p, j, lieu);
            err_set("F05", lieu, "groupe vide");
            return NULL;
        }
        a = (At *)xcalloc(1, sizeof(At));
        a->kind = A_GROUPE;
        a->items = items;
        ps_lieu(p, j, a->lieu);
        return a;
    }
    if (j->k == T_PUNCT && !strcmp(j->s, "[")) {
        ps_adv(p);
        a = (At *)xcalloc(1, sizeof(At));
        a->kind = A_TABLEAU;
        while (!ps_is_punct(p, "]", 0)) {
            Items *el = parse_items_simple(p);
            if (g_err_set) return NULL;
            if (!el || el->n == 0) {
                err_set("F05", "0:0", "élément de tableau vide");
                return NULL;
            }
            a->elems = (Items **)xrealloc(a->elems, (size_t)(a->nelems + 1) * sizeof(Items *));
            a->elems[a->nelems++] = el;
            if (ps_is_punct(p, ",", 0)) { ps_adv(p); continue; }
            break;
        }
        if (!ps_is_punct(p, "]", 0)) {
            err_set("F06", "0:0", "attendu ']'");
            return NULL;
        }
        ps_adv(p);
        ps_lieu(p, j, a->lieu);
        return a;
    }
    if (j->k == T_PUNCT && !strcmp(j->s, "{")) {
        ps_adv(p);
        a = (At *)xcalloc(1, sizeof(At));
        a->kind = A_DICO;
        while (!ps_is_punct(p, "}", 0)) {
            Items *k = parse_items(p, 1);
            if (g_err_set) return NULL;
            if (!ps_is_punct(p, ":", 0)) {
                err_set("F06", "0:0", "attendu ':'");
                return NULL;
            }
            ps_adv(p);
            Items *v = parse_items(p, 2);
            if (g_err_set) return NULL;
            a->keys = (Items **)xrealloc(a->keys, (size_t)(a->nentries + 1) * sizeof(Items *));
            a->vals = (Items **)xrealloc(a->vals, (size_t)(a->nentries + 1) * sizeof(Items *));
            a->keys[a->nentries] = k;
            a->vals[a->nentries] = v;
            a->nentries++;
            if (ps_is_punct(p, ",", 0)) { ps_adv(p); continue; }
            break;
        }
        if (!ps_is_punct(p, "}", 0)) {
            err_set("F06", "0:0", "attendu '}'");
            return NULL;
        }
        ps_adv(p);
        ps_lieu(p, j, a->lieu);
        return a;
    }
    err_set("F05", "0:0", "opérande manquant");
    return NULL;
}


/* 表元素 / 字典键值里用：遇到 , ] } : ⟦ ⟧ 或终止符就停 */
static int stop_commas(Ps *p)
{
    Tok *j = ps_pic(p, 0);
    if (j->k == T_FIN) return 1;
    if (j->k != T_PUNCT) return 0;
    return !strcmp(j->s, "·") || !strcmp(j->s, "∙") || !strcmp(j->s, ";") ||
           !strcmp(j->s, "⟦") || !strcmp(j->s, "⟧") || !strcmp(j->s, ")") ||
           !strcmp(j->s, "]") || !strcmp(j->s, "}") || !strcmp(j->s, ",") ||
           !strcmp(j->s, ":") || !strcmp(j->s, "@") || !strcmp(j->s, "»");
}

static Items *parse_items_simple(Ps *p)
{
    return parse_items(p, 1);
}

static At *parse_operande(Ps *p)
{
    Tok *j = ps_pic(p, 0);
    if (j->k == T_SYM && !strcmp(j->s, "-")) {
        ps_adv(p);
        At *inner = parse_primaire(p);
        if (!inner) return NULL;
        At *a = (At *)xcalloc(1, sizeof(At));
        a->kind = A_UNAIRE;
        a->uop = xstrdup("-");
        a->arg = inner;
        snprintf(a->lieu, sizeof a->lieu, "%s", inner->lieu);
        return a;
    }
    return parse_primaire(p);
}

static At *parse_value(Ps *p)
{
    At *base = parse_primaire(p);
    if (!base) return NULL;
    for (;;) {
        Tok *j = ps_pic(p, 0);
        if (j->k == T_PUNCT && !strcmp(j->s, "@")) {
            ps_adv(p);
            At *idx = parse_operande(p);
            if (!idx) return NULL;
            At *a = (At *)xcalloc(1, sizeof(At));
            a->kind = A_INDICE;
            a->base = base;
            a->idx = idx;
            ps_lieu(p, j, a->lieu);
            base = a;
            continue;
        }
        if (j->k == T_PUNCT && !strcmp(j->s, "»")) {
            ps_adv(p);
            At *cle = parse_operande(p);
            if (!cle) return NULL;
            At *a = (At *)xcalloc(1, sizeof(At));
            a->kind = A_CHAMP;
            a->base = base;
            a->cle = cle;
            ps_lieu(p, j, a->lieu);
            base = a;
            continue;
        }
        break;
    }
    return base;
}

/* 通用表达式列表：stop(p) 为真时停 */
static Items *parse_items(Ps *p, int mode)
{
    Items *xs = items_new();
    int derniere_valeur = 0;
    for (;;) {
        Tok *j = ps_pic(p, 0);
        if (j->k == T_FIN) break;
        if (mode == 0) {
            if (ps_stop_entete(p)) break;
        } else {
            if (stop_commas(p)) break;
        }
        if (j->k == T_SYM) {
            if (!strcmp(j->s, "-") && !derniere_valeur) {
                ps_adv(p);
                At *arg = parse_value(p);
                if (!arg) return NULL;
                At *a = (At *)xcalloc(1, sizeof(At));
                a->kind = A_UNAIRE;
                a->uop = xstrdup("-");
                a->arg = arg;
                ps_lieu(p, j, a->lieu);
                It *it = it_new(0);
                it->at = a;
                items_push(xs, it);
                derniere_valeur = 1;
                continue;
            }
            It *it = it_new(1);
            it->op = xstrdup(j->s);
            ps_lieu(p, j, it->lieu);
            items_push(xs, it);
            ps_adv(p);
            derniere_valeur = 0;
            continue;
        }
        if (j->k == T_MOT) {
            int bin = 0;
            for (int b = 0; MOTS_BINAIRES[b][0]; b++) {
                if (!strcmp(j->s, MOTS_BINAIRES[b][0])) {
                    It *it = it_new(1);
                    it->op = xstrdup(MOTS_BINAIRES[b][1]);
                    ps_lieu(p, j, it->lieu);
                    items_push(xs, it);
                    ps_adv(p);
                    bin = 1;
                    break;
                }
            }
            if (bin) { derniere_valeur = 0; continue; }
            if (!strcmp(j->s, "non")) {
                ps_adv(p);
                At *arg = parse_value(p);
                if (!arg) return NULL;
                At *a = (At *)xcalloc(1, sizeof(At));
                a->kind = A_UNAIRE;
                a->uop = xstrdup("non");
                a->arg = arg;
                ps_lieu(p, j, a->lieu);
                It *it = it_new(0);
                it->at = a;
                items_push(xs, it);
                derniere_valeur = 1;
                continue;
            }
        }
        if (j->k == T_PUNCT && is_stop_punct(j->s)) break;
        At *a = parse_value(p);
        if (!a) return NULL;
        It *it = it_new(0);
        it->at = a;
        items_push(xs, it);
        derniere_valeur = 1;
    }
    return xs;
}

/* `· ⟦ … ⟧ fin·` */
static Node **parse_fin_bloc(Ps *p, long *out_n)
{
    Tok *j = ps_pic(p, 0);
    if (!(j->k == T_PUNCT && (!strcmp(j->s, "·") || !strcmp(j->s, "∙") || !strcmp(j->s, ";")))) {
        err_set("F03", "0:0", "phrase non terminée par ·");
        return NULL;
    }
    ps_adv(p);
    if (!ps_is_punct(p, "⟦", 0)) { *out_n = -1; return NULL; }
    Node **b = parse_bloc(p, out_n);
    if (g_err_set) return NULL;
    Tok *f = ps_pic(p, 0);
    if (!(f->k == T_MOT && !strcmp(f->s, "fin"))) {
        err_set("F07", "0:0", "bloc sans fin");
        return NULL;
    }
    ps_adv(p);
    Tok *t = ps_pic(p, 0);
    if (!(t->k == T_PUNCT && (!strcmp(t->s, "·") || !strcmp(t->s, "∙") || !strcmp(t->s, ";")))) {
        err_set("F03", "0:0", "fin sans ·");
        return NULL;
    }
    ps_adv(p);
    return b;
}

static Node *node_new(int kind)
{
    Node *nd = (Node *)xcalloc(1, sizeof(Node));
    nd->kind = kind;
    return nd;
}

static void body_push(Node ***body, long *n, Node *nd)
{
    *body = (Node **)xrealloc(*body, (size_t)(*n + 1) * sizeof(Node *));
    (*body)[*n] = nd;
    (*n)++;
}

static Node **parse_bloc(Ps *p, long *out_n)
{
    if (!ps_is_punct(p, "⟦", 0)) {
        err_set("F04", "0:0", "bloc non ouvert");
        return NULL;
    }
    ps_adv(p);
    Node **body = NULL;
    long n = 0;
    for (;;) {
        Tok *j = ps_pic(p, 0);
        if (j->k == T_FIN) {
            err_set("F04", "0:0", "bloc non fermé");
            return NULL;
        }
        if (j->k == T_PUNCT && !strcmp(j->s, "⟧")) break;
        Node *nd = parse_phrase(p);
        if (!nd) return NULL;
        body_push(&body, &n, nd);
    }
    ps_adv(p);
    *out_n = n;
    return body;
}

/* sinonsi / sinon 接续 */
static int parse_continuation(Ps *p, Items **out_cond, Node ***out_body, long *out_n)
{
    long save = p->i;
    int saved_err = g_err_set;
    Items *items = parse_items(p, 0);
    if (g_err_set) { p->i = save; g_err_set = saved_err; return 0; }
    Tok *j = ps_pic(p, 0);
    if (!(j->k == T_MOT && (!strcmp(j->s, "sinonsi") || !strcmp(j->s, "sinon")))) {
        p->i = save;
        return 0;
    }
    int is_sinonsi = !strcmp(j->s, "sinonsi");
    ps_adv(p);
    long nb = 0;
    Node **body = parse_fin_bloc(p, &nb);
    if (g_err_set || body == NULL) {
        p->i = save;
        g_err_set = saved_err;
        return 0;
    }
    if (!is_sinonsi) {
        /* sinon 后面不应有条件 */
    }
    *out_cond = is_sinonsi ? items : NULL;
    *out_body = body;
    *out_n = nb;
    return 1;
}

static Node *parse_phrase(Ps *p)
{
    Tok *debut = ps_pic(p, 0);
    Items *items = parse_items(p, 0);
    if (g_err_set) return NULL;
    char *verb = NULL;
    char **params = NULL;
    int nparams = 0;
    char *var = NULL;
    Tok *j = ps_pic(p, 0);
    if (j->k == T_MOT && is_reserve(j->s) && !is_litteral(j->s)) {
        verb = xstrdup(j->s);
        ps_adv(p);
        if (!strcmp(verb, "prend")) {
            if (!ps_is_punct(p, "(", 0)) {
                err_set("F09", "0:0", "prend attend '('");
                return NULL;
            }
            ps_adv(p);
            if (ps_is_punct(p, ")", 0)) {
                ps_adv(p);
            } else {
                for (;;) {
                    Tok *q = ps_pic(p, 0);
                    if (q->k != T_MOT || is_reserve(q->s) || is_litteral(q->s)) {
                        err_set("F09", "0:0", "nom de paramètre attendu");
                        return NULL;
                    }
                    params = (char **)xrealloc(params, (size_t)(nparams + 1) * sizeof(char *));
                    params[nparams++] = xstrdup(q->s);
                    ps_adv(p);
                    if (ps_is_punct(p, ",", 0)) { ps_adv(p); continue; }
                    break;
                }
                if (!ps_is_punct(p, ")", 0)) {
                    err_set("F09", "0:0", "attendu ')'");
                    return NULL;
                }
                ps_adv(p);
            }
        } else if (!strcmp(verb, "pour-chaque")) {
            Tok *q = ps_pic(p, 0);
            if (q->k != T_MOT || is_reserve(q->s)) {
                err_set("F09", "0:0", "pour-chaque attend un nom de variable");
                return NULL;
            }
            var = xstrdup(q->s);
            ps_adv(p);
        }
    }
    if (verb && !strcmp(verb, "fin")) {
        err_set("F06", "0:0", "fin sans bloc");
        return NULL;
    }
    long nbody = -1;
    Node **body = parse_fin_bloc(p, &nbody);
    if (g_err_set) return NULL;
    int has_block = (nbody >= 0);
    if (nbody < 0) { nbody = 0; body = NULL; }

    Node *nd = node_new(!strcmp(verb ? verb : "", "si") ||
                        !strcmp(verb ? verb : "", "sinonsi") ? N_COND : N_PHRASE);
    nd->items = items;
    nd->verb = verb;
    nd->params = params;
    nd->nparams = nparams;
    nd->var = var;
    nd->body = body;
    nd->nbody = nbody;
    ps_lieu(p, debut, nd->lieu);

    if (nd->kind == N_COND && !has_block) {
        /* 与参考实现一致：错误发生在执行该句时，trace 里带这个动词 */
        ctx_trace_push(verb ? verb : "si");
        err_set("F08", nd->lieu, "%s sans bloc", verb ? verb : "si");
        ctx_trace_pop();
        return NULL;
    }
    if (nd->kind == N_COND) {
        long nb = 1;
        nd->branches = (void *)xcalloc(1, sizeof(*nd->branches));
        nd->branches[0].cond = items;
        nd->branches[0].body = body;
        nd->branches[0].nbody = nbody;
        for (;;) {
            Items *c2 = NULL;
            Node **b2 = NULL;
            long n2 = 0;
            if (!parse_continuation(p, &c2, &b2, &n2)) break;
            nd->branches = (void *)xrealloc(nd->branches, (size_t)(nb + 1) * sizeof(*nd->branches));
            nd->branches[nb].cond = c2;
            nd->branches[nb].body = b2;
            nd->branches[nb].nbody = n2;
            nb++;
        }
        nd->nbranches = nb;
        return nd;
    }
    if (nd->kind == N_COND) {
        err_set("F08", nd->lieu, "%s sans bloc", verb ? verb : "si");
        return NULL;
    }
    if (verb && !strcmp(verb, "sinon") && items && items->n) {
        err_set("F06", "0:0", "sinon n'a pas de condition");
        return NULL;
    }
    return nd;
}

static Node **parse_programme(Ps *p, long *out_n)
{
    Node **body = NULL;
    long n = 0;
    {
        Tok *t0 = ps_pic(p, 0);
        lieu_set(t0->line, t0->col);
    }
    while (ps_pic(p, 0)->k != T_FIN) {
        Node *nd = parse_phrase(p);
        if (!nd) return NULL;
        body_push(&body, &n, nd);
    }
    *out_n = n;
    return body;
}


/* ================================================================== */
/* 作用域                                                              */
/* ================================================================== */
typedef struct {
    char *name;
    Val *val;
} Var;

struct Scope {
    Var *v;
    long n, cap;
    Scope *parent;
};

static Scope *scope_new(Scope *parent)
{
    Scope *s = (Scope *)xcalloc(1, sizeof(Scope));
    s->parent = parent;
    return s;
}

static long scope_find_local(Scope *s, const char *name)
{
    for (long i = s->n - 1; i >= 0; i--)
        if (!strcmp(s->v[i].name, name)) return i;
    return -1;
}

static Scope *scope_find_scope(Scope *s, const char *name)
{
    for (; s; s = s->parent) {
        if (scope_find_local(s, name) >= 0) return s;
    }
    return NULL;
}

static void scope_set(Scope *s, const char *name, Val *v)
{
    long at = scope_find_local(s, name);
    if (at >= 0) { s->v[at].val = v; return; }
    if (s->n + 1 > s->cap) {
        long cap = s->cap ? s->cap * 2 : 8;
        s->v = (Var *)xrealloc(s->v, (size_t)cap * sizeof(Var));
        s->cap = cap;
    }
    s->v[s->n].name = xstrdup(name);
    s->v[s->n].val = v;
    s->n++;
}

static Val *scope_get(Scope *s, const char *name)
{
    Scope *at = scope_find_scope(s, name);
    if (!at) return NULL;
    return at->v[scope_find_local(at, name)].val;
}

/* ================================================================== */
/* 函数                                                                */
/* ================================================================== */
struct Fun {
    char *nom;
    char **params;
    int nparams;
    Node **body;
    long nbody;
    Scope *portee;
};

static Val *v_fun(Fun *f)
{
    Val *v = v_new(V_FUN);
    v->u.fn = f;
    return v;
}

/* struct Fun 已完整定义，可以取名字了 */
static const char *fun_name(Fun *f)
{
    return (f && f->nom) ? f->nom : "";
}

/* ================================================================== */
/* 解释器上下文                                                        */
/* ================================================================== */
typedef struct {
    /* 存储：{集合: [记录…]} */
    Val *store;
    char *store_path;
    char *root;
    int dirty;
    /* 控制流 */
    int ret_flag;
    Val *ret_val;
    int depth;
    FILE *out;
    int trace_n;
    char trace[8][96];
    Val *last_module;      /* 最近的模块结果 */
} Ctx;

static Ctx g_ctx;

static void ctx_trace_push(const char *name)
{
    if (g_trace.trace_n < 32 && name && *name) {
        snprintf(g_trace.trace[g_trace.trace_n], sizeof g_trace.trace[0], "%s", name);
        g_trace.trace_n++;
    }
}

static void ctx_trace_pop(void)
{
    if (g_trace.trace_n > 0) g_trace.trace_n--;
}

/* 判真 */
static int truthy(Val *v)
{
    if (!v || v->k == V_NUL) return 0;
    if (v->k == V_BOOL) return v->u.b;
    if (v->k == V_INT) return v->u.i != 0;
    if (v->k == V_FRAC) return v->u.f.n != 0;
    if (v->k == V_TEXT) return v->u.s.n > 0;
    if (v->k == V_LIST) return v->u.l.n > 0;
    if (v->k == V_DICT) return v->u.d.n > 0;
    return 1;
}

/* 深比较 */
static int val_eq(Val *a, Val *b)
{
    if (!a) a = v_nil();
    if (!b) b = v_nil();
    if (a->k == V_BOOL || b->k == V_BOOL)
        return a->k == V_BOOL && b->k == V_BOOL && a->u.b == b->u.b;
    if (is_num(a) && is_num(b)) {
        i64 an, ad, bn, bd;
        frac_parts(a, &an, &ad);
        frac_parts(b, &bn, &bd);
        /* a/b == c/d  <=>  a*d == c*b（用 __int128 防溢出） */
#ifdef _MSC_VER
        i128t l = to_i128(an) * to_i128(bd), r = to_i128(bn) * to_i128(ad);
        return l == r;
#else
        i128t l = to_i128(an) * to_i128(bd), r = to_i128(bn) * to_i128(ad);
        return l == r;
#endif
    }
    if (a->k == V_TEXT && b->k == V_TEXT)
        return a->u.s.n == b->u.s.n && !memcmp(a->u.s.p, b->u.s.p, a->u.s.n);
    if (a->k == V_LIST && b->k == V_LIST) {
        if (a->u.l.n != b->u.l.n) return 0;
        for (long i = 0; i < a->u.l.n; i++)
            if (!val_eq(a->u.l.v[i], b->u.l.v[i])) return 0;
        return 1;
    }
    if (a->k == V_DICT && b->k == V_DICT) {
        if (a->u.d.n != b->u.d.n) return 0;
        for (long i = 0; i < a->u.d.n; i++) {
            long at = dict_find(b, a->u.d.k[i]);
            if (at < 0) return 0;
            if (!val_eq(a->u.d.v[i], b->u.d.v[at])) return 0;
        }
        return 1;
    }
    if (a->k == V_NUL && b->k == V_NUL) return 1;
    if (a->k == V_FUN && b->k == V_FUN) return a->u.fn == b->u.fn;
    return 0;
}

static int val_rank(Val *v)
{
    if (is_num(v)) return 0;
    if (v->k == V_TEXT) return 1;
    if (v->k == V_BOOL) return 2;
    if (v->k == V_NUL) return 3;
    if (v->k == V_LIST) return 4;
    if (v->k == V_DICT) return 5;
    return 6;
}

static int val_cmp(Val *a, Val *b)
{
    if (is_num(a) && is_num(b)) {
        i64 an, ad, bn, bd;
        frac_parts(a, &an, &ad);
        frac_parts(b, &bn, &bd);
        i128t l = to_i128(an) * to_i128(bd), r = to_i128(bn) * to_i128(ad);
        return l < r ? -1 : (l > r ? 1 : 0);
    }
    if (a->k == V_TEXT && b->k == V_TEXT) {
        size_t n = a->u.s.n < b->u.s.n ? a->u.s.n : b->u.s.n;
        int c = memcmp(a->u.s.p, b->u.s.p, n);
        if (c) return c < 0 ? -1 : 1;
        if (a->u.s.n == b->u.s.n) return 0;
        return a->u.s.n < b->u.s.n ? -1 : 1;
    }
    int ra = val_rank(a), rb = val_rank(b);
    if (ra != rb) return ra < rb ? -1 : 1;
    {
        char *sa = json_string(a), *sb = json_string(b);
        int c = strcmp(sa, sb);
        free(sa);
        free(sb);
        return c < 0 ? -1 : (c > 0 ? 1 : 0);
    }
}

/* ================================================================== */
/* 求值                                                                */
/* ================================================================== */
static Val *eval_items(Items *items, Scope *sc);
static Val *eval_at(At *a, Scope *sc);
static void exec_body(Node **body, long n, Scope *sc, Val ***pile, long *npile);
static int64_t g_loop_guard;

static Val *num_add(Val *a, Val *b, const char *lieu);
static Val *num_sub(Val *a, Val *b, const char *lieu);
static Val *num_mul(Val *a, Val *b, const char *lieu);
static Val *num_div(Val *a, Val *b, const char *lieu);
static Val *num_mod(Val *a, Val *b, const char *lieu);
static Val *num_pow(Val *a, Val *b, const char *lieu);

static Val *v_frac_checked(i64 n, i64 d, const char *lieu)
{
    if (d == 0) {
        err_set("F13", lieu, "division par zéro");
        return NULL;
    }
    return v_frac(n, d);
}

/* 精确运算（用 __int128 中间量防溢出） */
static Val *num_add(Val *a, Val *b, const char *lieu)
{
    i64 an, ad, bn, bd;
    if (a->k == V_INT && b->k == V_INT) {
        i64 r;
        if (overflow_add(a->u.i, b->u.i, &r)) {
            err_set("F12", lieu, "entier hors du 64 bits");
            return NULL;
        }
        return v_int(r);
    }
    frac_parts(a, &an, &ad);
    frac_parts(b, &bn, &bd);
    i128t n = to_i128(an) * to_i128(bd) + to_i128(bn) * to_i128(ad);
    i128t d = to_i128(ad) * to_i128(bd);
    if (n > MAX_I64 || n < MIN_I64 || d > MAX_I64) {
        err_set("F12", lieu, "entier hors du 64 bits");
        return NULL;
    }
    return v_frac_checked((i64)n, (i64)d, lieu);
}

static Val *num_sub(Val *a, Val *b, const char *lieu)
{
    i64 an, ad, bn, bd;
    if (a->k == V_INT && b->k == V_INT) {
        i64 r;
        if (b->u.i == MIN_I64) {
            if (a->u.i <= 0) { err_set("F12", lieu, "entier hors du 64 bits"); return NULL; }
            return v_int(a->u.i - b->u.i);
        }
        if (overflow_add(a->u.i, -b->u.i, &r)) {
            err_set("F12", lieu, "entier hors du 64 bits");
            return NULL;
        }
        return v_int(r);
    }
    frac_parts(a, &an, &ad);
    frac_parts(b, &bn, &bd);
    i128t n = to_i128(an) * to_i128(bd) - to_i128(bn) * to_i128(ad);
    i128t d = to_i128(ad) * to_i128(bd);
    if (n > MAX_I64 || n < MIN_I64 || d > MAX_I64) {
        err_set("F12", lieu, "entier hors du 64 bits");
        return NULL;
    }
    return v_frac_checked((i64)n, (i64)d, lieu);
}

static Val *num_mul(Val *a, Val *b, const char *lieu)
{
    i64 an, ad, bn, bd;
    if (a->k == V_INT && b->k == V_INT) {
        i64 r;
        if (overflow_mul(a->u.i, b->u.i, &r)) {
            err_set("F12", lieu, "entier hors du 64 bits");
            return NULL;
        }
        return v_int(r);
    }
    frac_parts(a, &an, &ad);
    frac_parts(b, &bn, &bd);
    i128t n = to_i128(an) * to_i128(bn);
    i128t d = to_i128(ad) * to_i128(bd);
    if (n > MAX_I64 || n < MIN_I64 || d > MAX_I64) {
        err_set("F12", lieu, "entier hors du 64 bits");
        return NULL;
    }
    return v_frac_checked((i64)n, (i64)d, lieu);
}

static Val *num_div(Val *a, Val *b, const char *lieu)
{
    i64 an, ad, bn, bd;
    frac_parts(a, &an, &ad);
    frac_parts(b, &bn, &bd);
    if (bn == 0) {
        err_set("F13", lieu, "division par zéro");
        return NULL;
    }
    i128t n = to_i128(an) * to_i128(bd);
    i128t d = to_i128(ad) * to_i128(bn);
    if (d < 0) { n = -n; d = -d; }
    if (n > MAX_I64 || n < MIN_I64 || d > MAX_I64) {
        err_set("F12", lieu, "entier hors du 64 bits");
        return NULL;
    }
    return v_frac_checked((i64)n, (i64)d, lieu);
}

static Val *num_mod(Val *a, Val *b, const char *lieu)
{
    /* 向零截断：a - trunc(a/b)*b */
    i64 an, ad, bn, bd;
    frac_parts(a, &an, &ad);
    frac_parts(b, &bn, &bd);
    if (bn == 0) {
        err_set("F13", lieu, "modulo par zéro");
        return NULL;
    }
    /* q = trunc(a/b) */
    i128t num = to_i128(an) * to_i128(bd);
    i128t den = to_i128(ad) * to_i128(bn);
    if (den < 0) { num = -num; den = -den; }
#if HAS_I128
    i128t q = num / den;                   /* 整数除法：向零截断 */
#else
    i128t q = (i128t)(long long)(num / den);   /* long double：显式取整 */
#endif
    i128t rn = to_i128(an) * to_i128(bd) - q * to_i128(ad) * to_i128(bn);
    i128t rd = to_i128(ad) * to_i128(bd);
    if (rd < 0) { rn = -rn; rd = -rd; }
    if (rn > MAX_I64 || rn < MIN_I64 || rd > MAX_I64) {
        err_set("F12", lieu, "entier hors du 64 bits");
        return NULL;
    }
    return v_frac_checked((i64)rn, (i64)rd, lieu);
}

static Val *num_pow(Val *a, Val *b, const char *lieu)
{
    if (!is_int(b)) {
        err_set("F14", lieu, "exposant non entier");
        return NULL;
    }
    i64 e = b->u.i;
    i64 an, ad;
    frac_parts(a, &an, &ad);
    if (e == 0) {
        if (an == 0) return v_int(1);
        return v_int(1);
    }
    if (e < 0 && an == 0) {
        err_set("F13", lieu, "zéro à une puissance négative");
        return NULL;
    }
    if ((e > 1024 || e < -1024) && (an >= 2 || an <= -2)) {
        err_set("F12", lieu, "entier hors du 64 bits");
        return NULL;
    }
    i64 n = 1, d = 1;
    i64 k = e < 0 ? -e : e;
    for (i64 i = 0; i < k; i++) {
        i64 rn, rd;
        if (overflow_mul(n, an, &rn) || overflow_mul(d, ad, &rd)) {
            err_set("F12", lieu, "entier hors du 64 bits");
            return NULL;
        }
        n = rn;
        d = rd;
    }
    if (e < 0) {
        if (n == 0) {
            err_set("F13", lieu, "zéro à une puissance négative");
            return NULL;
        }
        i64 t = n; n = d; d = t;
    }
    if (n > MAX_I64 || n < MIN_I64 || d > MAX_I64) {
        err_set("F12", lieu, "entier hors du 64 bits");
        return NULL;
    }
    if (d < 0) { n = -n; d = -d; }
    return v_frac_checked((i64)n, (i64)d, lieu);
}

/* 二元运算 */
static Val *binop(const char *op, Val *a, Val *b, const char *lieu)
{
    if (!strcmp(op, "+")) {
        if (is_num(a) && is_num(b)) return num_add(a, b, lieu);
        if (a->k == V_TEXT && b->k == V_TEXT) {
            Sb sb;
            sb_ini(&sb);
            sb_addn(&sb, a->u.s.p, a->u.s.n);
            sb_addn(&sb, b->u.s.p, b->u.s.n);
            size_t n = sb.n;
            char *s = sb_take(&sb);
            Val *v = v_textn(s, n);
            free(s);
            return v;
        }
        if (a->k == V_LIST && b->k == V_LIST) {
            Val *xs = v_list();
            for (long i = 0; i < a->u.l.n; i++) list_push(xs, a->u.l.v[i]);
            for (long i = 0; i < b->u.l.n; i++) list_push(xs, b->u.l.v[i]);
            return xs;
        }
        err_set("F14", lieu, "+ sur types incompatibles");
        return NULL;
    }
    if (!strcmp(op, "-")) {
        if (!(is_num(a) && is_num(b))) { err_set("F14", lieu, "- sur non-nombres"); return NULL; }
        return num_sub(a, b, lieu);
    }
    if (!strcmp(op, "*")) {
        if (!(is_num(a) && is_num(b))) { err_set("F14", lieu, "* sur non-nombres"); return NULL; }
        return num_mul(a, b, lieu);
    }
    if (!strcmp(op, "/")) {
        if (!(is_num(a) && is_num(b))) { err_set("F14", lieu, "/ sur non-nombres"); return NULL; }
        return num_div(a, b, lieu);
    }
    if (!strcmp(op, "%")) {
        if (!(is_num(a) && is_num(b))) { err_set("F14", lieu, "% sur non-nombres"); return NULL; }
        return num_mod(a, b, lieu);
    }
    if (!strcmp(op, "**")) {
        if (!(is_num(a) && is_num(b))) { err_set("F14", lieu, "** sur non-nombres"); return NULL; }
        return num_pow(a, b, lieu);
    }
    if (!strcmp(op, "==")) return v_bool(val_eq(a, b));
    if (!strcmp(op, "!=")) return v_bool(!val_eq(a, b));
    if (!strcmp(op, ">") || !strcmp(op, "<") || !strcmp(op, ">=") || !strcmp(op, "<=")) {
        int c;
        if (is_num(a) && is_num(b)) c = val_cmp(a, b);
        else if (a->k == V_TEXT && b->k == V_TEXT) c = val_cmp(a, b);
        else { err_set("F14", lieu, "comparaison impossible"); return NULL; }
        if (!strcmp(op, ">")) return v_bool(c > 0);
        if (!strcmp(op, "<")) return v_bool(c < 0);
        if (!strcmp(op, ">=")) return v_bool(c >= 0);
        return v_bool(c <= 0);
    }
    if (!strcmp(op, "et")) return v_bool(truthy(a) && truthy(b));
    if (!strcmp(op, "ou")) return v_bool(truthy(a) || truthy(b));
    err_set("F01", lieu, "opérateur inconnu: %s", op);
    return NULL;
}


/* 取下标 / 取字段 */
static Val *do_index(Val *base, Val *idx, const char *lieu)
{
    if (!base) { err_set("F14", lieu, "indexation impossible"); return NULL; }
    if (base->k == V_TEXT || base->k == V_LIST) {
        if (!is_int(idx)) { err_set("F14", lieu, "indice non entier"); return NULL; }
        long k = (long)idx->u.i;
        long total = base->k == V_TEXT ? utf8_count(base->u.s.p, base->u.s.n) : base->u.l.n;
        if (k < 0) k += total;
        if (k < 0 || k >= total) {
            err_set("F15", lieu, "indice hors bornes: %lld", (long long)idx->u.i);
            return NULL;
        }
        if (base->k == V_LIST) return base->u.l.v[k];
        {
            const char *at = NULL;
            int L = utf8_at(base->u.s.p, base->u.s.n, k, &at);
            return v_textn(at, (size_t)L);
        }
    }
    if (base->k == V_DICT) {
        if (idx->k != V_TEXT) { err_set("F14", lieu, "clé non Texte"); return NULL; }
        long at = dict_find(base, idx->u.s.p);
        if (at < 0) { err_set("F16", lieu, "clé absente: %s", idx->u.s.p); return NULL; }
        return base->u.d.v[at];
    }
    err_set("F14", lieu, "indexation impossible");
    return NULL;
}

static Val *do_champ(Val *base, Val *cle, const char *lieu)
{
    if (!base || base->k != V_DICT) { err_set("F14", lieu, "champ sur non-Dictionnaire"); return NULL; }
    if (!cle || cle->k != V_TEXT) { err_set("F14", lieu, "nom de champ non Texte"); return NULL; }
    long at = dict_find(base, cle->u.s.p);
    if (at < 0) { err_set("F16", lieu, "champ absent: %s", cle->u.s.p); return NULL; }
    return base->u.d.v[at];
}

static Val *eval_at(At *a, Scope *sc)
{
    if (!a) return v_nil();
    switch (a->kind) {
    case A_NOMBRE: return a->val;
    case A_TEXTE: return a->val;
    case A_LITTERAL: return a->val;
    case A_NOM: {
        Val *v = scope_get(sc, a->name);
        if (!v) {
            err_set("F10", a->lieu, "nom non défini: %s", a->name);
            return NULL;
        }
        return v;
    }
    case A_GROUPE: {
        Val *v = eval_items(a->items, sc);
        if (g_err_set) return NULL;
        if (!v) { err_set("F05", a->lieu, "groupe vide"); return NULL; }
        return v;
    }
    case A_TABLEAU: {
        Val *xs = v_list();
        for (long i = 0; i < a->nelems; i++) {
            Val *v = eval_items(a->elems[i], sc);
            if (g_err_set) return NULL;
            list_push(xs, v ? v : v_nil());
        }
        return xs;
    }
    case A_DICO: {
        Val *d = v_dict();
        for (long i = 0; i < a->nentries; i++) {
            Val *k = eval_items(a->keys[i], sc);
            if (g_err_set) return NULL;
            if (!k || k->k != V_TEXT) { err_set("F14", a->lieu, "clé de dictionnaire non Texte"); return NULL; }
            Val *v = eval_items(a->vals[i], sc);
            if (g_err_set) return NULL;
            dict_put(d, k->u.s.p, v ? v : v_nil());
        }
        return d;
    }
    case A_INDICE: {
        Val *b = eval_at(a->base, sc);
        if (g_err_set) return NULL;
        Val *i = eval_at(a->idx, sc);
        if (g_err_set) return NULL;
        return do_index(b, i, a->lieu);
    }
    case A_CHAMP: {
        Val *b = eval_at(a->base, sc);
        if (g_err_set) return NULL;
        Val *c = eval_at(a->cle, sc);
        if (g_err_set) return NULL;
        return do_champ(b, c, a->lieu);
    }
    case A_UNAIRE: {
        Val *v = eval_at(a->arg, sc);
        if (g_err_set) return NULL;
        if (!strcmp(a->uop, "non")) return v_bool(!truthy(v));
        if (!is_num(v)) { err_set("F14", a->lieu, "moins unaire sur non-nombre"); return NULL; }
        {
            i64 n, d;
            frac_parts(v, &n, &d);
            if (n == MIN_I64) { err_set("F12", a->lieu, "entier hors du 64 bits"); return NULL; }
            return v_frac(-n, d);
        }
    }
    }
    err_set("F01", "0:0", "atome inconnu");
    return NULL;
}

/* 表达式求值：返回**整个值栈**（调用方负责 free）。严格左到右，后缀式。 */
static Val **eval_stack(Items *items, Scope *sc, long *out_n)
{
    *out_n = 0;
    if (!items) return NULL;
    Val **pile = NULL;
    long np = 0;
    long i = 0;
    for (; i < items->n; i++) {
        It *it = items->v[i];
        if (it->kind == 1) {
            if (np >= 2) {
                Val *b = pile[--np];
                Val *a = pile[--np];
                Val *r = binop(it->op, a, b, it->lieu);
                if (g_err_set) { free(pile); return NULL; }
                pile = (Val **)xrealloc(pile, (size_t)(np + 1) * sizeof(Val *));
                pile[np++] = r;
            } else if (np == 1 && i + 1 < items->n && items->v[i + 1]->kind != 1) {
                Val *a = pile[--np];
                Val *b = eval_at(items->v[i + 1]->at, sc);
                if (g_err_set) { free(pile); return NULL; }
                i++;
                Val *r = binop(it->op, a, b, it->lieu);
                if (g_err_set) { free(pile); return NULL; }
                pile = (Val **)xrealloc(pile, (size_t)(np + 1) * sizeof(Val *));
                pile[np++] = r;
            } else {
                err_set("F05", it->lieu, "opérande manquant");
                free(pile);
                return NULL;
            }
        } else {
            Val *v = eval_at(it->at, sc);
            if (g_err_set) { free(pile); return NULL; }
            pile = (Val **)xrealloc(pile, (size_t)(np + 1) * sizeof(Val *));
            pile[np++] = v;
        }
    }
    *out_n = np;
    return pile;
}

/* 表达式列表求值：取栈顶 */
static Val *eval_items(Items *items, Scope *sc)
{
    long np = 0;
    Val **pile = eval_stack(items, sc, &np);
    if (g_err_set) { free(pile); return NULL; }
    Val *out = np ? pile[np - 1] : v_nil();
    free(pile);
    return out;
}

/* 绑定 / 重绑定 */
static void do_bind_apply(const char *verbe, const char *target, Val *v, Scope *sc, const char *lieu);

static void do_bind(const char *verbe, Items *items, Scope *sc, Val ***pile, long *npile, const char *lieu)
{
    const char *target = NULL;
    Items sub;                 /* 必须活到 eval_items 之后 */
    Items *expr = NULL;
    if (!items || items->n == 0) {
        err_set("F05", lieu, "affectation sans valeur");
        return;
    }
    if (items->n == 1 && items->v[0]->kind == 0 && items->v[0]->at->kind == A_NOM) {
        /* 栈顶绑定：名 est· */
        if (*npile <= 0) { err_set("F05", lieu, "affectation: pile vide"); return; }
        Val *v = (*pile)[--(*npile)];
        target = items->v[0]->at->name;
        do_bind_apply(verbe, target, v, sc, lieu);
        return;
    }
    if (items->n >= 2 && items->v[items->n - 1]->kind == 0 &&
        items->v[items->n - 1]->at->kind == A_NOM) {
        /* 值 名字 devient· ：名字是最后一项，表达式 = 前面所有项 */
        target = items->v[items->n - 1]->at->name;
        sub.v = items->v;
        sub.n = items->n - 1;
        expr = &sub;
    } else if (items->v[0]->kind == 0 && items->v[0]->at->kind == A_NOM) {
        /* 目标写最前：x 1 plus devient·（等价 x 1 plus x devient·）
           表达式 = 全部 items（含开头的 x），求值结果绑定到 x */
        target = items->v[0]->at->name;
        expr = items;
    } else {
        err_set("F08", lieu, "affectation sans nom cible");
        return;
    }
    if (expr->n == 0) {
        err_set("F05", lieu, "affectation sans valeur");
        return;
    }
    Val *v = eval_items(expr, sc);
    if (g_err_set) return;
    do_bind_apply(verbe, target, v, sc, lieu);
}


/* 真正写入作用域 */
static void do_bind_apply(const char *verbe, const char *target, Val *v, Scope *sc, const char *lieu)
{
    if (!target) {
        err_set("F08", lieu, "affectation sans nom cible");
        return;
    }
    if (!strcmp(verbe, "devient")) {
        Scope *at = scope_find_scope(sc, target);
        if (!at) {
            err_set("F11", lieu, "rebind d'un nom inconnu: %s", target);
            return;
        }
        scope_set(at, target, v);
        return;
    }
    scope_set(sc, target, v);
}

/* 前向声明 */
static Val *call_fun(Fun *fn, Val **args, long nargs, const char *lieu, Scope *caller);

/* 拉丁字母大小写映射（U+00C0–U+024F；其它文字原样返回） */
static unsigned cp_case(unsigned cp, int up)
{
    if (cp < 0x80) {
        if (up && cp >= 'a' && cp <= 'z') return cp - 32;
        if (!up && cp >= 'A' && cp <= 'Z') return cp + 32;
        return cp;
    }
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return up ? cp : cp + 32;
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return up ? cp - 32 : cp;
    if (cp == 0xFF) return up ? 0x178 : cp;
    if (cp == 0x178) return up ? cp : 0xFF;
    if (cp == 0x130) return up ? cp : 'i';
    if (cp == 0x131) return up ? 'I' : cp;
    if (cp >= 0x100 && cp <= 0x137) {
        if (up) return (cp % 2 == 0) ? cp : cp - 1;
        return (cp % 2 == 1) ? cp : cp + 1;
    }
    if (cp >= 0x139 && cp <= 0x148) {
        if (up) return (cp % 2 == 1) ? cp : cp - 1;
        return (cp % 2 == 0) ? cp : cp + 1;
    }
    if (cp >= 0x14A && cp <= 0x177) {
        if (up) return (cp % 2 == 0) ? cp : cp - 1;
        return (cp % 2 == 1) ? cp : cp + 1;
    }
    if (cp >= 0x179 && cp <= 0x17E) {
        if (up) return (cp % 2 == 1) ? cp : cp - 1;
        return (cp % 2 == 0) ? cp : cp + 1;
    }
    if (cp >= 0x180 && cp <= 0x24F) {
        /* 近似：偶数大写 / 奇数小写 的字母对 */
        if (up) return (cp % 2 == 0) ? cp : cp - 1;
        return (cp % 2 == 1) ? cp : cp + 1;
    }
    return cp;
}

static Val *builtin(const char *nom, Val **args, long nargs, const char *lieu);
static Val *host_call(const char *nom, Val **args, long nargs, const char *lieu);

/* 取一个可迭代序列（pour-chaque） */
static Val **iter_of(Val *c, long *out_n, const char *lieu)
{
    *out_n = 0;
    if (!c) { err_set("F14", lieu, "pour-chaque attend Tableau/Texte/Dictionnaire"); return NULL; }
    if (c->k == V_LIST) {
        Val **v = (Val **)xmalloc(sizeof(Val *) * (size_t)(c->u.l.n + 1));
        for (long i = 0; i < c->u.l.n; i++) v[i] = c->u.l.v[i];
        *out_n = c->u.l.n;
        return v;
    }
    if (c->k == V_TEXT) {
        long n = utf8_count(c->u.s.p, c->u.s.n);
        Val **v = (Val **)xmalloc(sizeof(Val *) * (size_t)(n + 1));
        for (long i = 0; i < n; i++) {
            const char *at = NULL;
            int L = utf8_at(c->u.s.p, c->u.s.n, i, &at);
            v[i] = v_textn(at, (size_t)L);
        }
        *out_n = n;
        return v;
    }
    if (c->k == V_DICT) {
        Val **v = (Val **)xmalloc(sizeof(Val *) * (size_t)(c->u.d.n + 1));
        for (long i = 0; i < c->u.d.n; i++) v[i] = v_text(c->u.d.k[i]);
        *out_n = c->u.d.n;
        return v;
    }
    err_set("F14", lieu, "pour-chaque attend Tableau/Texte/Dictionnaire");
    return NULL;
}

/* 执行语句块（pile 是共享栈） */
static void exec_body(Node **body, long n, Scope *sc, Val ***pile, long *npile)
{
    for (long i = 0; i < n; i++) {
        if (g_err_set || g_ctx.ret_flag) return;
        Node *nd = body[i];
        if (nd->kind == N_COND) {
            int done = 0;
            for (long b = 0; b < nd->nbranches; b++) {
                if (nd->branches[b].cond == NULL) {
                    Scope *inner = scope_new(sc);
                    exec_body(nd->branches[b].body, nd->branches[b].nbody, inner, pile, npile);
                    done = 1;
                    break;
                }
                Val *c = eval_items(nd->branches[b].cond, sc);
                if (g_err_set) return;
                if (truthy(c)) {
                    Scope *inner = scope_new(sc);
                    exec_body(nd->branches[b].body, nd->branches[b].nbody, inner, pile, npile);
                    done = 1;
                    break;
                }
            }
            (void)done;
            continue;
        }
        const char *verb = nd->verb;
        if (verb) ctx_trace_push(verb);

        if (!verb) {
            if (nd->body) {
                err_set("F08", nd->lieu, "bloc sans verbe");
                if (verb) ctx_trace_pop();
                return;
            }
            /* 空语句（例如连续两个 `·`）什么都不做 —— 与参考实现一致 */
            if (!nd->items || nd->items->n == 0) {
                if (verb) ctx_trace_pop();
                continue;
            }
            Val *v = eval_items(nd->items, sc);
            if (g_err_set) { if (verb) ctx_trace_pop(); return; }
            *pile = (Val **)xrealloc(*pile, (size_t)(*npile + 1) * sizeof(Val *));
            (*pile)[(*npile)++] = v;
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "vaut") || !strcmp(verb, "est") || !strcmp(verb, "devient")) {
            do_bind(verb, nd->items, sc, pile, npile, nd->lieu);
            if (g_err_set) { if (verb) ctx_trace_pop(); return; }
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "affiche")) {
            Val *v = NULL;
            if (nd->items && nd->items->n) {
                v = eval_items(nd->items, sc);
                if (g_err_set) { if (verb) ctx_trace_pop(); return; }
            } else {
                v = *npile > 0 ? (*pile)[*npile - 1] : v_nil();
            }
            {
                char *t = text_of(v);
                FILE *o = g_ctx.out ? g_ctx.out : stdout;
                fputs(t, o);
                fputc('\n', o);
                fflush(o);
                free(t);
            }
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "rends")) {
            Val *v = NULL;
            if (nd->items && nd->items->n) {
                v = eval_items(nd->items, sc);
                if (g_err_set) { if (verb) ctx_trace_pop(); return; }
            } else {
                v = *npile > 0 ? (*pile)[*npile - 1] : v_nil();
            }
            if (g_ctx.depth > 0) {
                g_ctx.ret_flag = 1;
                g_ctx.ret_val = v;
                if (verb) ctx_trace_pop();
                return;
            }
            *pile = (Val **)xrealloc(*pile, (size_t)(*npile + 1) * sizeof(Val *));
            (*pile)[(*npile)++] = v;
            g_ctx.last_module = v;
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "noie")) {
            if (*npile > 0) (*npile)--;
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "applique")) {
            /* 后缀调用：整个表达式求值 -> 末尾是函数，前面是参数 */
            long nv = 0;
            Val **vals = eval_stack(nd->items, sc, &nv);
            if (g_err_set) { free(vals); if (verb) ctx_trace_pop(); return; }
            if (nv < 1) {
                free(vals);
                err_set("F05", nd->lieu, "applique sans fonction");
                if (verb) ctx_trace_pop();
                return;
            }
            Val *fnv = vals[nv - 1];
            if (!fnv || fnv->k != V_FUN) {
                free(vals);
                err_set("F14", nd->lieu, "applique attend une Fonction");
                if (verb) ctx_trace_pop();
                return;
            }
            Val *r = call_fun(fnv->u.fn, vals, nv - 1, nd->lieu, sc);
            free(vals);
            if (g_err_set) { if (verb) ctx_trace_pop(); return; }
            *pile = (Val **)xrealloc(*pile, (size_t)(*npile + 1) * sizeof(Val *));
            (*pile)[(*npile)++] = r;
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "prend")) {
            /* 函数定义：名字是 items 最后一个原子 */
            Items *items = nd->items;
            const char *name = NULL;
            if (items && items->n >= 1 && items->v[items->n - 1]->kind == 0 &&
                items->v[items->n - 1]->at->kind == A_NOM)
                name = items->v[items->n - 1]->at->name;
            if (!name) {
                err_set("F09", nd->lieu, "prend attend un nom de fonction");
                if (verb) ctx_trace_pop();
                return;
            }
            Fun *f = (Fun *)xcalloc(1, sizeof(Fun));
            f->nom = xstrdup(name);
            f->params = nd->params;
            f->nparams = nd->nparams;
            f->body = nd->body;
            f->nbody = nd->nbody;
            f->portee = sc;
            scope_set(sc, name, v_fun(f));
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "tantque")) {
            if (!nd->body) {
                err_set("F08", nd->lieu, "tantque sans bloc");
                if (verb) ctx_trace_pop();
                return;
            }
            long tours = 0;
            for (;;) {
                Val *c = eval_items(nd->items, sc);
                if (g_err_set) { if (verb) ctx_trace_pop(); return; }
                if (!truthy(c)) break;
                tours++;
                if (tours > 2000000) {
                    err_set("F90", nd->lieu, "boucle tantque trop longue");
                    if (verb) ctx_trace_pop();
                    return;
                }
                Scope *inner = scope_new(sc);
                exec_body(nd->body, nd->nbody, inner, pile, npile);
                if (g_err_set || g_ctx.ret_flag) { if (verb) ctx_trace_pop(); return; }
            }
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "pour-chaque")) {
            if (!nd->body) {
                err_set("F08", nd->lieu, "pour-chaque sans bloc");
                if (verb) ctx_trace_pop();
                return;
            }
            Val *coll = eval_items(nd->items, sc);
            if (g_err_set) { if (verb) ctx_trace_pop(); return; }
            long ne = 0;
            Val **elems = iter_of(coll, &ne, nd->lieu);
            if (!elems) { if (verb) ctx_trace_pop(); return; }
            for (long q = 0; q < ne; q++) {
                Scope *inner = scope_new(sc);
                scope_set(inner, nd->var, elems[q]);
                exec_body(nd->body, nd->nbody, inner, pile, npile);
                if (g_err_set || g_ctx.ret_flag) break;
            }
            free(elems);
            if (verb) ctx_trace_pop();
            continue;
        }
        if (!strcmp(verb, "si") || !strcmp(verb, "sinonsi") || !strcmp(verb, "sinon")) {
            err_set("F08", nd->lieu, "%s sans bloc", verb);
            if (verb) ctx_trace_pop();
            return;
        }
        /* 内置动词 / 宿主动词：参数 = 整个表达式求值后的值栈 */
        if (in_list(verb, VERBES_BUILTIN) || in_list(verb, HOSTES)) {
            long nv = 0;
            Val **vals = eval_stack(nd->items, sc, &nv);
            if (g_err_set) { free(vals); if (verb) ctx_trace_pop(); return; }
            long got = nv;
            Val *r;
            if (in_list(verb, VERBES_BUILTIN)) r = builtin(verb, vals, got, nd->lieu);
            else r = host_call(verb, vals, got, nd->lieu);
            free(vals);
            if (g_err_set) { if (verb) ctx_trace_pop(); return; }
            *pile = (Val **)xrealloc(*pile, (size_t)(*npile + 1) * sizeof(Val *));
            (*pile)[(*npile)++] = r ? r : v_nil();
            if (verb) ctx_trace_pop();
            continue;
        }
        err_set("F08", nd->lieu, "verbe inconnu: %s", verb);
        if (verb) ctx_trace_pop();
        return;
    }
}

/* 调用函数 */
static Val *call_fun(Fun *fn, Val **args, long nargs, const char *lieu, Scope *caller)
{
    if (!fn) { err_set("F14", lieu, "pas une fonction"); return NULL; }
    if (nargs != fn->nparams) {
        err_set("F17", lieu, "attendu %d arguments, reçu %d", fn->nparams, (int)nargs);
        return NULL;
    }
    g_ctx.depth++;
    if (g_ctx.depth > 400) {
        g_ctx.depth--;
        err_set("F90", lieu, "récursion trop profonde");
        return NULL;
    }
    Scope *sc = scope_new(fn->portee);
    for (int i = 0; i < fn->nparams; i++) scope_set(sc, fn->params[i], args[i]);
    ctx_trace_push(fn->nom);
    Val **pile = NULL;
    long npile = 0;
    int saved_ret = g_ctx.ret_flag;
    Val *saved_val = g_ctx.ret_val;
    g_ctx.ret_flag = 0;
    g_ctx.ret_val = NULL;
    exec_body(fn->body, fn->nbody, sc, &pile, &npile);
    Val *r;
    if (g_ctx.ret_flag) r = g_ctx.ret_val;
    else if (g_err_set) r = NULL;
    else r = npile > 0 ? pile[npile - 1] : v_nil();
    g_ctx.ret_flag = saved_ret;
    g_ctx.ret_val = saved_val;
    free(pile);
    ctx_trace_pop();
    g_ctx.depth--;
    (void)caller;
    return r;
}


/* ================================================================== */
/* 内置动词                                                            */
/* ================================================================== */
static int arity_of(const char *nom)
{
    if (!strcmp(nom, "mesure") || !strcmp(nom, "en_texte") || !strcmp(nom, "en_nombre") ||
        !strcmp(nom, "normalise") || !strcmp(nom, "bas") || !strcmp(nom, "haut") ||
        !strcmp(nom, "clefs") || !strcmp(nom, "teneurs") || !strcmp(nom, "trie") ||
        !strcmp(nom, "trié") || !strcmp(nom, "somme") || !strcmp(nom, "json")) return 1;
    if (!strcmp(nom, "découpe") || !strcmp(nom, "recoud") || !strcmp(nom, "contient") ||
        !strcmp(nom, "ajoute")) return 2;
    if (!strcmp(nom, "bribe") || !strcmp(nom, "bribe-écris") || !strcmp(nom, "champ")) return 3;
    return -1;
}

static Val *builtin(const char *nom, Val **args, long nargs, const char *lieu)
{
    int need = arity_of(nom);
    if (need >= 0 && nargs != need) {
        err_set("F17", lieu, "%s attend %d arguments, reçu %d", nom, need, (int)nargs);
        return NULL;
    }
    if (!strcmp(nom, "mesure")) {
        Val *v = args[0];
        if (!v) return v_int(0);
        if (v->k == V_TEXT) return v_int((i64)v->u.s.n);
        if (v->k == V_LIST) return v_int(v->u.l.n);
        if (v->k == V_DICT) return v_int(v->u.d.n);
        if (v->k == V_INT) {
            char b[24];
            snprintf(b, sizeof b, "%lld", v->u.i);
            return v_int((i64)strlen(b));
        }
        if (v->k == V_FRAC) {
            char *t = num_to_text(v);
            i64 n = (i64)strlen(t);
            free(t);
            return v_int(n);
        }
        if (v->k == V_BOOL) return v_int(1);
        if (v->k == V_NUL) return v_int(0);
        err_set("F14", lieu, "mesure impossible");
        return NULL;
    }
    if (!strcmp(nom, "en_texte")) {
        char *t = text_of(args[0]);
        Val *v = v_text(t);
        free(t);
        return v;
    }
    if (!strcmp(nom, "en_nombre")) {
        Val *v = args[0];
        if (!v) return v_nil();
        if (is_num(v)) return v;
        if (v->k != V_TEXT) return v_nil();
        /* 去首尾空白 */
        char *s = xstrndup(v->u.s.p, v->u.s.n);
        char *a = s;
        while (*a == ' ' || *a == '\t' || *a == '\n' || *a == '\r') a++;
        char *b = a + strlen(a);
        while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\n' || b[-1] == '\r')) b--;
        *b = 0;
        if (!*a) { free(s); return v_nil(); }
        int neg = 0;
        char *q = a;
        if (*q == '+' || *q == '-') { neg = (*q == '-'); q++; }
        int has_dot = strchr(q, '.') != NULL;
        if (!has_dot) {
            int ok = 1;
            for (char *r = q; *r; r++) if (!isdigit((unsigned char)*r)) { ok = 0; break; }
            if (ok && *q) {
                errno = 0;
                long long n = strtoll(a, NULL, 10);
                if (errno == ERANGE) { free(s); return v_nil(); }
                free(s);
                return v_int(n);
            }
            free(s);
            return v_nil();
        }
        /* 小数：按十进制精确转换 */
        i64 num = 0, den = 1;
        char *dot = strchr(q, '.');
        int digits_after = 0;
        for (char *r = q; *r; r++) {
            if (*r == '.') { digits_after = 1; continue; }
            if (!isdigit((unsigned char)*r)) { free(s); return v_nil(); }
            if (num > (MAX_I64 - (*r - '0')) / 10) { free(s); return v_nil(); }
            num = num * 10 + (*r - '0');
            if (digits_after) {
                if (den > MAX_I64 / 10) { free(s); return v_nil(); }
                den *= 10;
            }
        }
        (void)dot;
        if (neg) num = -num;
        free(s);
        return v_frac(num, den);
    }
    if (!strcmp(nom, "normalise")) {
        if (!is_num(args[0])) { err_set("F14", lieu, "normalise attend un nombre"); return NULL; }
        {
            i64 n, d;
            frac_parts(args[0], &n, &d);
            return v_frac(n, d);
        }
    }
    if (!strcmp(nom, "bas") || !strcmp(nom, "haut")) {
        if (args[0]->k != V_TEXT) {
            err_set("F14", lieu, "%s attend un Texte", nom);
            return NULL;
        }
        Sb sb;
        sb_ini(&sb);
        int up = !strcmp(nom, "haut");
        {
            const char *t = args[0]->u.s.p;
            size_t n = args[0]->u.s.n;
            long total = utf8_count(t, n);
            for (long k = 0; k < total; k++) {
                const char *at = NULL;
                int L = utf8_at(t, n, k, &at);
                unsigned char c0 = (unsigned char)at[0];
                if (L == 1) {
                    unsigned char c = c0;
                    if (up && c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
                    if (!up && c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
                    sb_addc(&sb, (char)c);
                    continue;
                }
                unsigned cp = 0;
                if (L == 2) cp = ((unsigned)(c0 & 0x1F) << 6) | (unsigned)(at[1] & 0x3F);
                else if (L == 3) cp = ((unsigned)(c0 & 0x0F) << 12) |
                                      ((unsigned)(at[1] & 0x3F) << 6) | (unsigned)(at[2] & 0x3F);
                else if (L == 4) cp = ((unsigned)(c0 & 0x07) << 18) |
                                      ((unsigned)(at[1] & 0x3F) << 12) |
                                      ((unsigned)(at[2] & 0x3F) << 6) | (unsigned)(at[3] & 0x3F);
                cp = cp_case(cp, up);
                {
                    Sb tmp;
                    sb_ini(&tmp);
                    utf8_put(&tmp, cp);
                    sb_addn(&sb, tmp.p, tmp.n);
                    free(tmp.p);
                }
            }
        }
        size_t n = sb.n;
        char *s = sb_take(&sb);
        Val *v = v_textn(s, n);
        free(s);
        return v;
    }
    if (!strcmp(nom, "découpe")) {
        Val *t = args[0], *sep = args[1];
        if (t->k != V_TEXT || sep->k != V_TEXT) {
            err_set("F14", lieu, "découpe attend (Texte, Texte)");
            return NULL;
        }
        Val *xs = v_list();
        if (t->u.s.n == 0) return xs;
        if (sep->u.s.n == 0) {
            long n = utf8_count(t->u.s.p, t->u.s.n);
            for (long i = 0; i < n; i++) {
                const char *at = NULL;
                int L = utf8_at(t->u.s.p, t->u.s.n, i, &at);
                list_push(xs, v_textn(at, (size_t)L));
            }
            return xs;
        }
        /* 按分隔符切（字节级查找） */
        const char *s = t->u.s.p;
        size_t n = t->u.s.n, sl = sep->u.s.n;
        size_t start = 0, i = 0;
        while (i + sl <= n) {
            if (!memcmp(s + i, sep->u.s.p, sl)) {
                list_push(xs, v_textn(s + start, i - start));
                i += sl;
                start = i;
                continue;
            }
            i++;
        }
        list_push(xs, v_textn(s + start, n - start));
        return xs;
    }
    if (!strcmp(nom, "recoud")) {
        Val *xs = args[0], *sep = args[1];
        if (xs->k != V_LIST || sep->k != V_TEXT) {
            err_set("F14", lieu, "recoud attend (Tableau, Texte)");
            return NULL;
        }
        Sb sb;
        sb_ini(&sb);
        for (long i = 0; i < xs->u.l.n; i++) {
            if (i) sb_addn(&sb, sep->u.s.p, sep->u.s.n);
            char *t = text_of(xs->u.l.v[i]);
            sb_adds(&sb, t);
            free(t);
        }
        size_t n = sb.n;
        char *s = sb_take(&sb);
        Val *v = v_textn(s, n);
        free(s);
        return v;
    }
    if (!strcmp(nom, "contient")) {
        Val *a = args[0], *b = args[1];
        if (a->k == V_TEXT) {
            if (b->k != V_TEXT) { err_set("F14", lieu, "contient attend un Texte"); return NULL; }
            if (b->u.s.n == 0) return v_bool(1);
            if (b->u.s.n > a->u.s.n) return v_bool(0);
            for (size_t i = 0; i + b->u.s.n <= a->u.s.n; i++)
                if (!memcmp(a->u.s.p + i, b->u.s.p, b->u.s.n)) return v_bool(1);
            return v_bool(0);
        }
        if (a->k == V_LIST) {
            for (long i = 0; i < a->u.l.n; i++)
                if (val_eq(a->u.l.v[i], b)) return v_bool(1);
            return v_bool(0);
        }
        if (a->k == V_DICT) {
            if (b->k != V_TEXT) { err_set("F14", lieu, "clé non Texte"); return NULL; }
            return v_bool(dict_find(a, b->u.s.p) >= 0);
        }
        err_set("F14", lieu, "contient impossible");
        return NULL;
    }
    if (!strcmp(nom, "clefs") || !strcmp(nom, "teneurs")) {
        Val *d = args[0];
        if (d->k != V_DICT) {
            err_set("F14", lieu, "%s attend un Dictionnaire", nom);
            return NULL;
        }
        Val *xs = v_list();
        for (long i = 0; i < d->u.d.n; i++)
            list_push(xs, !strcmp(nom, "clefs") ? v_text(d->u.d.k[i]) : d->u.d.v[i]);
        return xs;
    }
    if (!strcmp(nom, "ajoute")) {
        Val *xs = args[0], *x = args[1];
        if (xs->k != V_LIST) { err_set("F14", lieu, "ajoute attend un Tableau"); return NULL; }
        list_push(xs, x);
        return v_int(xs->u.l.n);
    }
    if (!strcmp(nom, "bribe")) {
        Val *x = args[0], *ds = args[1], *ls = args[2];
        if (!is_int(ds) || !is_int(ls)) {
            err_set("F14", lieu, "bribe attend (x, Entier, Entier)");
            return NULL;
        }
        long d = ds->u.i < 0 ? 0 : (long)ds->u.i;
        long L = ls->u.i < 0 ? 0 : (long)ls->u.i;
        if (x->k == V_TEXT) {
            long total = utf8_count(x->u.s.p, x->u.s.n);
            if (d > total) d = total;
            if (d + L > total) L = total - d;
            long b0 = utf8_off(x->u.s.p, x->u.s.n, d);
            long b1 = utf8_off(x->u.s.p, x->u.s.n, d + L);
            return v_textn(x->u.s.p + b0, (size_t)(b1 - b0));
        }
        if (x->k == V_LIST) {
            Val *xs = v_list();
            for (long i = d; i < x->u.l.n && i < d + L; i++) list_push(xs, x->u.l.v[i]);
            return xs;
        }
        err_set("F14", lieu, "bribe attend Texte ou Tableau");
        return NULL;
    }
    if (!strcmp(nom, "bribe-écris")) {
        Val *xs = args[0], *is = args[1], *v = args[2];
        if (xs->k != V_LIST) { err_set("F14", lieu, "bribe-écris attend un Tableau"); return NULL; }
        if (!is_int(is)) { err_set("F14", lieu, "bribe-écris attend un indice Entier"); return NULL; }
        if (is->u.i < 0 || is->u.i >= xs->u.l.n) {
            err_set("F15", lieu, "indice hors bornes: %lld", is->u.i);
            return NULL;
        }
        xs->u.l.v[is->u.i] = v;
        return xs;
    }
    if (!strcmp(nom, "trie") || !strcmp(nom, "trié")) {
        Val *xs = args[0];
        if (xs->k != V_LIST) { err_set("F14", lieu, "%s attend un Tableau", nom); return NULL; }
        Val *dst = xs;
        if (!strcmp(nom, "trié")) {
            dst = v_list();
            for (long i = 0; i < xs->u.l.n; i++) list_push(dst, xs->u.l.v[i]);
        }
        /* 插入排序（小规模够用，且稳定） */
        for (long i = 1; i < dst->u.l.n; i++) {
            Val *key = dst->u.l.v[i];
            long j = i - 1;
            while (j >= 0 && val_cmp(dst->u.l.v[j], key) > 0) {
                dst->u.l.v[j + 1] = dst->u.l.v[j];
                j--;
            }
            dst->u.l.v[j + 1] = key;
        }
        return dst;
    }
    if (!strcmp(nom, "somme")) {
        Val *xs = args[0];
        if (xs->k != V_LIST) { err_set("F14", lieu, "somme attend un Tableau"); return NULL; }
        Val *acc = v_int(0);
        for (long i = 0; i < xs->u.l.n; i++) {
            if (!is_num(xs->u.l.v[i])) { err_set("F14", lieu, "somme: élément non numérique"); return NULL; }
            acc = num_add(acc, xs->u.l.v[i], lieu);
            if (g_err_set) return NULL;
        }
        return acc;
    }
    if (!strcmp(nom, "champ")) {
        Val *d = args[0], *k = args[1], *v = args[2];
        if (d->k != V_DICT) { err_set("F14", lieu, "champ attend un Dictionnaire"); return NULL; }
        if (k->k != V_TEXT) { err_set("F14", lieu, "nom de champ non Texte"); return NULL; }
        Val *out = v_dict();
        for (long i = 0; i < d->u.d.n; i++) dict_put(out, d->u.d.k[i], d->u.d.v[i]);
        if (v && v->k != V_NUL) dict_put(out, k->u.s.p, v);
        else dict_del(out, k->u.s.p);
        return out;
    }
    if (!strcmp(nom, "json")) {
        char *s = json_string(args[0]);
        Val *v = v_text(s);
        free(s);
        return v;
    }
    err_set("F08", lieu, "verbe inconnu: %s", nom);
    return NULL;
}


/* ================================================================== */
/* 宿主动词：全部 C 原生实现（存储 / 时钟 / 跨程序调用）               */
/* ================================================================== */

/* ------------------------------------------------------------------ */
/* Windows：中文路径必须走宽字符 API（ANSI 版在 UTF-8 代码页下会失败） */
/* ------------------------------------------------------------------ */
#ifdef _WIN32
static wchar_t *w_from_utf8(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)xmalloc(sizeof(wchar_t) * (size_t)n);
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static FILE *tf_open(const char *path, const char *mode)
{
    wchar_t *wp = w_from_utf8(path);
    if (!wp) return NULL;
    wchar_t wm[8];
    int i = 0;
    for (; mode[i] && i < 7; i++) wm[i] = (wchar_t)mode[i];
    wm[i] = 0;
    FILE *f = _wfopen(wp, wm);
    free(wp);
    return f;
}

static int tf_remove(const char *path)
{
    wchar_t *wp = w_from_utf8(path);
    if (!wp) return -1;
    int r = _wremove(wp);
    free(wp);
    return r;
}

static int tf_rename(const char *from, const char *to)
{
    wchar_t *a = w_from_utf8(from), *b = w_from_utf8(to);
    if (!a || !b) { free(a); free(b); return -1; }
    int r = _wrename(a, b);
    free(a);
    free(b);
    return r;
}

static int tf_stat_exists(const char *path)
{
    struct _stat64 st;
    wchar_t *wp = w_from_utf8(path);
    if (!wp) return 0;
    int r = _wstat64(wp, &st);
    free(wp);
    return r == 0 && (st.st_mode & _S_IFREG);
}
#else
static FILE *tf_open(const char *path, const char *mode) { return fopen(path, mode); }
static int tf_remove(const char *path) { return remove(path); }
static int tf_rename(const char *a, const char *b) { return rename(a, b); }
static int tf_stat_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}
#endif

static void store_load(void)
{
    g_ctx.store = v_dict();
    if (!g_ctx.store_path) return;
    FILE *f = tf_open(g_ctx.store_path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return; }
    char *buf = (char *)xmalloc((size_t)n + 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    buf[got] = 0;
    fclose(f);
    Val *v = json_parse(buf);
    free(buf);
    if (v && v->k == V_DICT) g_ctx.store = v;
}

static void store_save(void)
{
    if (!g_ctx.store_path || !g_ctx.store) return;
    char *s = json_string(g_ctx.store);
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s.tmp", g_ctx.store_path);
    FILE *f = tf_open(tmp, "wb");
    if (!f) { free(s); return; }
    fputs(s, f);
    fclose(f);
    tf_remove(g_ctx.store_path);
    tf_rename(tmp, g_ctx.store_path);
    free(s);
    g_ctx.dirty = 0;
}

static Val *store_coll(const char *name)
{
    if (!g_ctx.store || g_ctx.store->k != V_DICT) {
        g_ctx.store = v_dict();
    }
    long at = dict_find(g_ctx.store, name);
    if (at >= 0 && g_ctx.store->u.d.v[at]->k == V_LIST) return g_ctx.store->u.d.v[at];
    Val *xs = v_list();
    dict_put(g_ctx.store, name, xs);
    return xs;
}

static i64 rec_id(Val *rec)
{
    if (!rec || rec->k != V_DICT) return -1;
    long at = dict_find(rec, "id");
    if (at < 0) return -1;
    Val *v = rec->u.d.v[at];
    if (!is_int(v)) return -1;
    return v->u.i;
}

static void now_text(char *out, size_t cap)
{
    time_t t = time(NULL);
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    strftime(out, cap, "%Y-%m-%dT%H:%M:%S", &tmv);
}

/* 目录递归列出 .tra（相对路径、无扩展名） */
static void list_tra(const char *dir, const char *rel, Val *out)
{
#ifdef _WIN32
    char pattern[1400];
    snprintf(pattern, sizeof pattern, "%s\\*", dir);
    wchar_t *wp = w_from_utf8(pattern);
    if (!wp) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wp, &fd);
    free(wp);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        int wn = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, NULL, 0, NULL, NULL);
        if (wn <= 0) continue;
        char *name = (char *)xmalloc((size_t)wn);
        WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, wn, NULL, NULL);
        char full[1400], nrel[1400];
        snprintf(full, sizeof full, "%s\\%s", dir, name);
        if (rel && *rel) snprintf(nrel, sizeof nrel, "%s/%s", rel, name);
        else snprintf(nrel, sizeof nrel, "%s", name);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            list_tra(full, nrel, out);
        } else {
            size_t L = strlen(nrel);
            if (L > 4 && !strcmp(nrel + L - 4, ".tra")) {
                nrel[L - 4] = 0;
                list_push(out, v_text(nrel));
            }
        }
        free(name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    (void)dir; (void)rel; (void)out; (void)pattern;
#endif
}

static int sort_cmp_text(const void *a, const void *b)
{
    Val *x = *(Val **)a, *y = *(Val **)b;
    return strcmp(x->u.s.p, y->u.s.p);
}

/* 载入文件并返回已求值的解释器作用域（用于跨程序调用） */
static Scope *load_file(const char *path, char *errbuf, size_t errcap);

static Val *host_call(const char *nom, Val **args, long nargs, const char *lieu)
{
    if (!strcmp(nom, "carnet_lister")) {
        if (nargs != 1 || args[0]->k != V_TEXT) { err_set("F17", lieu, "carnet_lister attend (集合)"); return NULL; }
        Val *xs = store_coll(args[0]->u.s.p);
        Val *out = v_list();
        for (long i = 0; i < xs->u.l.n; i++) list_push(out, xs->u.l.v[i]);
        return out;
    }
    if (!strcmp(nom, "carnet_compter")) {
        if (nargs != 1 || args[0]->k != V_TEXT) { err_set("F17", lieu, "carnet_compter attend (集合)"); return NULL; }
        return v_int(store_coll(args[0]->u.s.p)->u.l.n);
    }
    if (!strcmp(nom, "carnet_lire")) {
        if (nargs != 2 || args[0]->k != V_TEXT || !is_int(args[1])) {
            err_set("F17", lieu, "carnet_lire attend (集合, id)");
            return NULL;
        }
        Val *xs = store_coll(args[0]->u.s.p);
        for (long i = 0; i < xs->u.l.n; i++)
            if (rec_id(xs->u.l.v[i]) == args[1]->u.i) return xs->u.l.v[i];
        return v_nil();
    }
    if (!strcmp(nom, "carnet_ecrire")) {
        if (nargs != 2 || args[0]->k != V_TEXT || args[1]->k != V_DICT) {
            err_set("F17", lieu, "carnet_ecrire attend (集合, 记录)");
            return NULL;
        }
        Val *xs = store_coll(args[0]->u.s.p);
        Val *rec = v_dict();
        for (long i = 0; i < args[1]->u.d.n; i++) dict_put(rec, args[1]->u.d.k[i], args[1]->u.d.v[i]);
        i64 id = rec_id(rec);
        if (id >= 0) {
            for (long i = 0; i < xs->u.l.n; i++) {
                if (rec_id(xs->u.l.v[i]) == id) {
                    xs->u.l.v[i] = rec;
                    store_save();
                    return rec;
                }
            }
        }
        i64 maxid = 0;
        for (long i = 0; i < xs->u.l.n; i++) {
            i64 v = rec_id(xs->u.l.v[i]);
            if (v > maxid) maxid = v;
        }
        dict_put(rec, "id", v_int(maxid + 1));
        list_push(xs, rec);
        store_save();
        return rec;
    }
    if (!strcmp(nom, "carnet_fusionner")) {
        if (nargs != 3 || args[0]->k != V_TEXT || !is_int(args[1]) || args[2]->k != V_DICT) {
            err_set("F17", lieu, "carnet_fusionner attend (集合, id, 变更)");
            return NULL;
        }
        Val *xs = store_coll(args[0]->u.s.p);
        for (long i = 0; i < xs->u.l.n; i++) {
            if (rec_id(xs->u.l.v[i]) == args[1]->u.i) {
                Val *rec = v_dict();
                Val *old = xs->u.l.v[i];
                for (long k = 0; k < old->u.d.n; k++) dict_put(rec, old->u.d.k[k], old->u.d.v[k]);
                for (long k = 0; k < args[2]->u.d.n; k++) dict_put(rec, args[2]->u.d.k[k], args[2]->u.d.v[k]);
                dict_put(rec, "id", v_int(args[1]->u.i));
                xs->u.l.v[i] = rec;
                store_save();
                return rec;
            }
        }
        return v_nil();
    }
    if (!strcmp(nom, "carnet_retirer")) {
        if (nargs != 2 || args[0]->k != V_TEXT || !is_int(args[1])) {
            err_set("F17", lieu, "carnet_retirer attend (集合, id)");
            return NULL;
        }
        Val *xs = store_coll(args[0]->u.s.p);
        for (long i = 0; i < xs->u.l.n; i++) {
            if (rec_id(xs->u.l.v[i]) == args[1]->u.i) {
                for (long j = i; j + 1 < xs->u.l.n; j++) xs->u.l.v[j] = xs->u.l.v[j + 1];
                xs->u.l.n--;
                store_save();
                return v_bool(1);
            }
        }
        return v_bool(0);
    }
    if (!strcmp(nom, "carnet_vider")) {
        if (nargs != 1 || args[0]->k != V_TEXT) { err_set("F17", lieu, "carnet_vider attend (集合)"); return NULL; }
        Val *xs = store_coll(args[0]->u.s.p);
        i64 n = xs->u.l.n;
        xs->u.l.n = 0;
        store_save();
        return v_int(n);
    }
    if (!strcmp(nom, "horloge_maintenant")) {
        char buf[32];
        now_text(buf, sizeof buf);
        return v_text(buf);
    }
    if (!strcmp(nom, "voix_dire")) {
        if (nargs != 1) { err_set("F17", lieu, "voix_dire attend (文本)"); return NULL; }
        char *t = text_of(args[0]);
        fprintf(stderr, "[trait] %s\n", t);
        free(t);
        return v_nil();
    }
    if (!strcmp(nom, "voix_signaler")) {
        return v_nil();
    }
    if (!strcmp(nom, "atelier_evaluer")) {
        if (nargs != 1 || args[0]->k != V_TEXT) { err_set("F17", lieu, "atelier_evaluer attend (源码)"); return NULL; }
        long nt = 0;
        Toks *ts = lex(args[0]->u.s.p, &nt);
        if (!ts) return NULL;
        Ps p;
        p.ts = ts;
        p.i = 0;
        long nb = 0;
        Node **body = parse_programme(&p, &nb);
        if (g_err_set) return NULL;
        Scope *sc = scope_new(NULL);
        Val **pile = NULL;
        long np = 0;
        int saved = g_ctx.depth;
        g_ctx.depth = 0;
        exec_body(body, nb, sc, &pile, &np);
        g_ctx.depth = saved;
        Val *r = np ? pile[np - 1] : v_nil();
        free(pile);
        return g_err_set ? NULL : r;
    }
    if (!strcmp(nom, "atelier_lancer")) {
        if (nargs != 3 || args[0]->k != V_TEXT || args[1]->k != V_TEXT) {
            err_set("F17", lieu, "atelier_lancer attend (文件, 函数, 参数序列)");
            return NULL;
        }
        char path[1024];
        const char *file = args[0]->u.s.p;
        if (g_ctx.root && file[0] != '/' && file[0] != '\\' &&
            !(file[0] && file[1] == ':')) {
            snprintf(path, sizeof path, "%s/%s", g_ctx.root, file);
        } else {
            snprintf(path, sizeof path, "%s", file);
        }
        size_t L = strlen(path);
        if (!(L > 4 && !strcmp(path + L - 4, ".tra"))) {
            strncat(path, ".tra", sizeof(path) - strlen(path) - 1);
        }
        char eb[512];
        Scope *sc = load_file(path, eb, sizeof eb);
        if (!sc) {
            err_set("F90", lieu, "程序加载失败: %s", eb);
            return NULL;
        }
        Val *fn = scope_get(sc, args[1]->u.s.p);
        if (!fn || fn->k != V_FUN) {
            err_set("F90", lieu, "没有这个函数: %s", args[1]->u.s.p);
            return NULL;
        }
        long na = 0;
        Val **av = NULL;
        if (args[2]->k == V_LIST) {
            na = args[2]->u.l.n;
            av = (Val **)xmalloc(sizeof(Val *) * (size_t)(na + 1));
            for (long i = 0; i < na; i++) av[i] = args[2]->u.l.v[i];
        } else {
            na = 1;
            av = (Val **)xmalloc(sizeof(Val *) * 2);
            av[0] = args[2];
        }
        Val *r = call_fun(fn->u.fn, av, na, lieu, NULL);
        free(av);
        return r;
    }
    if (!strcmp(nom, "atelier_noms")) {
        Val *out = v_list();
        if (g_ctx.root) list_tra(g_ctx.root, "", out);
        qsort(out->u.l.v, (size_t)out->u.l.n, sizeof(Val *), sort_cmp_text);
        return out;
    }
    err_set("F08", lieu, "宿主动词未知: %s", nom);
    return NULL;
}

/* 读文件 + 解析 + 求值，返回作用域 */
static Scope *load_file(const char *path, char *errbuf, size_t errcap)
{
    FILE *f = tf_open(path, "rb");
    if (!f) {
        snprintf(errbuf, errcap, "找不到文件 %s", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *src = (char *)xmalloc((size_t)(n > 0 ? n : 0) + 1);
    size_t got = fread(src, 1, (size_t)(n > 0 ? n : 0), f);
    src[got] = 0;
    fclose(f);
    /* 去 BOM */
    if ((unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB &&
        (unsigned char)src[2] == 0xBF) memmove(src, src + 3, got - 2);
    long nt = 0;
    Toks *ts = lex(src, &nt);
    free(src);
    if (!ts) {
        snprintf(errbuf, errcap, "%s", g_err.message);
        return NULL;
    }
    Ps p;
    p.ts = ts;
    p.i = 0;
    long nb = 0;
    Node **body = parse_programme(&p, &nb);
    if (g_err_set) {
        snprintf(errbuf, errcap, "%s @ %s", g_err.message, g_err.lieu);
        return NULL;
    }
    Scope *sc = scope_new(NULL);
    Val **pile = NULL;
    long np = 0;
    int saved_depth = g_ctx.depth;
    g_ctx.depth = 0;
    int saved_ret = g_ctx.ret_flag;
    g_ctx.ret_flag = 0;
    exec_body(body, nb, sc, &pile, &np);
    g_ctx.ret_flag = saved_ret;
    g_ctx.depth = saved_depth;
    free(pile);
    if (g_err_set) {
        snprintf(errbuf, errcap, "%s @ %s", g_err.message, g_err.lieu);
        return NULL;
    }
    return sc;
}


/* ================================================================== */
/* 公共：求值一个文件 / 一段源码                                       */
/* ================================================================== */
static void print_json(FILE *f, Val *v)
{
    char *s = json_string(v);
    fputs(s, f);
    fputc('\n', f);
    free(s);
}

static void print_error(FILE *f)
{
    Sb b;
    sb_ini(&b);
    sb_adds(&b, "{\"faute\":{\"code\":");
    {
        Sb q;
        sb_ini(&q);
        sb_addc(&q, '"');
        json_escape(&q, g_err.code ? g_err.code : "F90",
                    strlen(g_err.code ? g_err.code : "F90"));
        sb_addc(&q, '"');
        char *t = sb_take(&q);
        sb_adds(&b, t);
        free(t);
    }
    sb_adds(&b, ",\"lieu\":\"");
    sb_adds(&b, g_err.lieu);
    sb_adds(&b, "\",\"trace\":[");
    for (int i = 0; i < g_err.ntrace; i++) {
        if (i) sb_addc(&b, ',');
        sb_addc(&b, '"');
        json_escape(&b, g_err.trace[i], strlen(g_err.trace[i]));
        sb_addc(&b, '"');
    }
    sb_adds(&b, "],\"message\":\"");
    json_escape(&b, g_err.message, strlen(g_err.message));
    sb_adds(&b, "\"}}");
    char *s = sb_take(&b);
    fputs(s, f);
    fputc('\n', f);
    free(s);
}

/* 求值源码，返回模块结果（失败返回 NULL 且 g_err_set） */
static Val *eval_source(const char *src, const char *name, Scope **out_scope)
{
    long nt = 0;
    Toks *ts = lex(src, &nt);
    if (!ts) return NULL;
    Ps p;
    p.ts = ts;
    p.i = 0;
    long nb = 0;
    Node **body = parse_programme(&p, &nb);
    if (g_err_set) return NULL;
    Scope *sc = scope_new(NULL);
    Val **pile = NULL;
    long np = 0;
    int saved = g_ctx.depth;
    g_ctx.depth = 0;
    int savedret = g_ctx.ret_flag;
    g_ctx.ret_flag = 0;
    exec_body(body, nb, sc, &pile, &np);
    g_ctx.ret_flag = savedret;
    g_ctx.depth = saved;
    Val *r = np ? pile[np - 1] : v_nil();
    free(pile);
    (void)name;
    if (g_err_set) return NULL;
    if (out_scope) *out_scope = sc;
    return r;
}

static char *read_all(FILE *f)
{
    Sb b;
    sb_ini(&b);
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) sb_addn(&b, buf, n);
    return sb_take(&b);
}

static char *read_file_text(const char *path)
{
    FILE *f = tf_open(path, "rb");
    if (!f) return NULL;
    char *s = read_all(f);
    fclose(f);
    if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB &&
        (unsigned char)s[2] == 0xBF) memmove(s, s + 3, strlen(s + 3) + 1);
    return s;
}

/* ast / tokens 输出（结构体形式，给人看 + 机器读） */
static void dump_at(At *a);
static void dump_items(Items *xs);
static void dump_body(Node **body, long n);

static void dump_at(At *a)
{
    if (!a) { printf("null"); return; }
    switch (a->kind) {
    case A_NOMBRE: {
        char *t = text_of(a->val);
        printf("{\"t\":\"nombre\",\"v\":%s}", t);
        free(t);
        break;
    }
    case A_TEXTE: {
        printf("{\"t\":\"texte\",\"v\":");
        char *s = json_string(a->val);
        fputs(s, stdout);
        free(s);
        putchar('}');
        break;
    }
    case A_LITTERAL: {
        char *t = text_of(a->val);
        printf("{\"t\":\"litteral\",\"v\":\"%s\"}", t);
        free(t);
        break;
    }
    case A_NOM: printf("{\"t\":\"nom\",\"v\":\"%s\"}", a->name); break;
    case A_GROUPE:
        printf("{\"t\":\"groupe\",\"items\":");
        dump_items(a->items);
        putchar('}');
        break;
    case A_TABLEAU:
        printf("{\"t\":\"tableau\",\"elements\":[");
        for (long i = 0; i < a->nelems; i++) {
            if (i) putchar(',');
            dump_items(a->elems[i]);
        }
        printf("]}");
        break;
    case A_DICO:
        printf("{\"t\":\"dictionnaire\",\"entrees\":[");
        for (long i = 0; i < a->nentries; i++) {
            if (i) putchar(',');
            putchar('[');
            dump_items(a->keys[i]);
            putchar(',');
            dump_items(a->vals[i]);
            putchar(']');
        }
        printf("]}");
        break;
    case A_INDICE:
        printf("{\"t\":\"indice\",\"base\":");
        dump_at(a->base);
        printf(",\"idx\":");
        dump_at(a->idx);
        putchar('}');
        break;
    case A_CHAMP:
        printf("{\"t\":\"champ\",\"base\":");
        dump_at(a->base);
        printf(",\"cle\":");
        dump_at(a->cle);
        putchar('}');
        break;
    case A_UNAIRE:
        printf("{\"t\":\"unaire\",\"op\":\"%s\",\"arg\":", a->uop);
        dump_at(a->arg);
        putchar('}');
        break;
    }
}

static void dump_items(Items *xs)
{
    printf("[");
    for (long i = 0; xs && i < xs->n; i++) {
        if (i) putchar(',');
        It *it = xs->v[i];
        if (it->kind == 1) printf("{\"t\":\"op\",\"v\":");
        if (it->kind == 1) {
            Sb b;
            sb_ini(&b);
            sb_addc(&b, '"');
            json_escape(&b, it->op, strlen(it->op));
            sb_addc(&b, '"');
            char *s = sb_take(&b);
            fputs(s, stdout);
            free(s);
            putchar('}');
        } else {
            dump_at(it->at);
        }
    }
    printf("]");
}

static void dump_body(Node **body, long n)
{
    printf("[");
    for (long i = 0; i < n; i++) {
        if (i) putchar(',');
        Node *nd = body[i];
        if (nd->kind == N_COND) {
            printf("{\"type\":\"cond\",\"branches\":[");
            for (long b = 0; b < nd->nbranches; b++) {
                if (b) putchar(',');
                printf("{\"cond\":");
                if (nd->branches[b].cond) dump_items(nd->branches[b].cond);
                else printf("null");
                printf(",\"body\":");
                dump_body(nd->branches[b].body, nd->branches[b].nbody);
                putchar('}');
            }
            printf("]}");
            continue;
        }
        printf("{\"type\":\"phrase\",\"verb\":");
        if (nd->verb) printf("\"%s\"", nd->verb);
        else printf("null");
        printf(",\"items\":");
        dump_items(nd->items);
        if (nd->params) {
            printf(",\"params\":[");
            for (int q = 0; q < nd->nparams; q++) {
                if (q) putchar(',');
                printf("\"%s\"", nd->params[q]);
            }
            printf("]");
        }
        if (nd->var) printf(",\"var\":\"%s\"", nd->var);
        if (nd->body) {
            printf(",\"block\":");
            dump_body(nd->body, nd->nbody);
        }
        printf(",\"pos\":\"%s\"}", nd->lieu);
    }
    printf("]");
}

/* ================================================================== */
/* --server：逐行 JSON-RPC                                             */
/* ================================================================== */
typedef struct {
    char *file;
    Scope *sc;
} FileCache;

static FileCache g_cache[512];
static int g_ncache = 0;

static Scope *cached_file(const char *path, char *err, size_t errcap)
{
    for (int i = 0; i < g_ncache; i++) {
        if (!strcmp(g_cache[i].file, path)) return g_cache[i].sc;
    }
    Scope *sc = load_file(path, err, errcap);
    if (sc && g_ncache < 512) {
        g_cache[g_ncache].file = xstrdup(path);
        g_cache[g_ncache].sc = sc;
        g_ncache++;
    }
    return sc;
}

static void rpc_reply(FILE *o, int id, int ok, Val *val, const char *raw_json)
{
    fprintf(o, "{\"id\":%d,\"ok\":%s", id, ok ? "true" : "false");
    if (ok) {
        fputs(",\"value\":", o);
        if (raw_json) fputs(raw_json, o);
        else {
            char *s = json_string(val);
            fputs(s, o);
            free(s);
        }
    } else {
        fputs(",\"error\":{\"code\":\"", o);
        fputs(g_err.code ? g_err.code : "F90", o);
        fputs("\",\"lieu\":\"", o);
        fputs(g_err.lieu, o);
        fputs("\",\"trace\":[", o);
        for (int i = 0; i < g_err.ntrace; i++) {
            if (i) fputc(',', o);
            fputc('"', o);
            fputs(g_err.trace[i], o);
            fputc('"', o);
        }
        fputs("],\"message\":\"", o);
        Sb b;
        sb_ini(&b);
        json_escape(&b, g_err.message, strlen(g_err.message));
        char *s = sb_take(&b);
        fputs(s, o);
        free(s);
        fputs("\"}", o);
    }
    fputs("}\n", o);
    fflush(o);
}

/* 从 JSON 里取一个字符串字段（简单版本，够用） */
static char *jget_str(Val *d, const char *k)
{
    if (!d || d->k != V_DICT) return NULL;
    long at = dict_find(d, k);
    if (at < 0) return NULL;
    Val *v = d->u.d.v[at];
    if (v->k != V_TEXT) return NULL;
    return v->u.s.p;
}

static Val *jget(Val *d, const char *k)
{
    if (!d || d->k != V_DICT) return NULL;
    long at = dict_find(d, k);
    if (at < 0) return NULL;
    return d->u.d.v[at];
}

static int run_server(const char *store, const char *root)
{
    g_ctx.store_path = (char *)store;
    g_ctx.root = (char *)root;
    store_load();
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    while ((n = getline(&line, &cap, stdin)) > 0) {
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (n == 0) continue;
        err_clear();
        Val *req = json_parse(line);
        if (!req || req->k != V_DICT) {
            err_set("F90", "0:0", "requête JSON invalide");
            rpc_reply(stdout, 0, 0, NULL, NULL);
            continue;
        }
        Val *idv = jget(req, "id");
        int id = (idv && is_int(idv)) ? (int)idv->u.i : 0;
        if (!idv) id = -1;                 /* 没有 id 就回 -1，调用方可据此判断 */
        char *cmd = jget_str(req, "cmd");
        if (!cmd) {
            err_set("F90", "0:0", "缺少 cmd");
            rpc_reply(stdout, id, 0, NULL, NULL);
            continue;
        }
        if (!strcmp(cmd, "quit") || !strcmp(cmd, "exit")) {
            break;
        }
        if (!strcmp(cmd, "ping")) {
            printf("{\"id\":%d,\"ok\":true,\"value\":{\"engine\":\"trait\","
                   "\"version\":\"3.0.0\",\"mode\":\"c\"}}\n", id);
            fflush(stdout);
            continue;
        }
        if (!strcmp(cmd, "eval")) {
            char *src = jget_str(req, "source");
            if (!src) {
                err_set("F90", "0:0", "eval 缺少 source");
                rpc_reply(stdout, id, 0, NULL, NULL);
                continue;
            }
            Val *r = eval_source(src, "<eval>", NULL);
            if (g_err_set) rpc_reply(stdout, id, 0, NULL, NULL);
            else rpc_reply(stdout, id, 1, r, NULL);
            continue;
        }
        if (!strcmp(cmd, "call")) {
            char *file = jget_str(req, "file");
            char *func = jget_str(req, "func");
            if (!file || !func) {
                err_set("F90", "0:0", "call 需要 file 与 func");
                rpc_reply(stdout, id, 0, NULL, NULL);
                continue;
            }
            char path[1024];
            if (g_ctx.root && file[0] != '/' && file[0] != '\\' &&
                !(file[0] && file[1] == ':'))
                snprintf(path, sizeof path, "%s/%s", g_ctx.root, file);
            else
                snprintf(path, sizeof path, "%s", file);
            size_t L = strlen(path);
            if (!(L > 4 && !strcmp(path + L - 4, ".tra")))
                strncat(path, ".tra", sizeof(path) - strlen(path) - 1);
            char err[512];
            Scope *sc = cached_file(path, err, sizeof err);
            if (!sc) {
                err_set("F90", "0:0", "%s", err);
                rpc_reply(stdout, id, 0, NULL, NULL);
                continue;
            }
            Val *fn = scope_get(sc, func);
            if (!fn || fn->k != V_FUN) {
                err_set("F90", "0:0", "函数不存在: %s", func);
                rpc_reply(stdout, id, 0, NULL, NULL);
                continue;
            }
            Val *arg = jget(req, "arg");
            Val *av[1];
            long na = 0;
            if (arg) { av[0] = arg; na = 1; }
            Val *r = call_fun(fn->u.fn, av, na, "<rpc>", NULL);
            if (g_err_set) rpc_reply(stdout, id, 0, NULL, NULL);
            else rpc_reply(stdout, id, 1, r, NULL);
            continue;
        }
        if (!strcmp(cmd, "names")) {
            char *file = jget_str(req, "file");
            if (!file) {
                /* 没给 file：列 --root 下全部 .tra */
                Val *all = v_list();
                if (g_ctx.root) list_tra(g_ctx.root, "", all);
                qsort(all->u.l.v, (size_t)all->u.l.n, sizeof(Val *), sort_cmp_text);
                rpc_reply(stdout, id, 1, all, NULL);
                continue;
            }
            char path[1024];
            if (g_ctx.root && file[0] != '/' && file[0] != '\\' &&
                !(file[0] && file[1] == ':'))
                snprintf(path, sizeof path, "%s/%s", g_ctx.root, file);
            else
                snprintf(path, sizeof path, "%s", file);
            size_t L = strlen(path);
            if (!(L > 4 && !strcmp(path + L - 4, ".tra")))
                strncat(path, ".tra", sizeof(path) - strlen(path) - 1);
            char err[512];
            Scope *sc = cached_file(path, err, sizeof err);
            if (!sc) {
                err_set("F90", "0:0", "%s", err);
                rpc_reply(stdout, id, 0, NULL, NULL);
                continue;
            }
            Val *xs = v_list();
            for (long i = 0; i < sc->n; i++)
                if (sc->v[i].val && sc->v[i].val->k == V_FUN) list_push(xs, v_text(sc->v[i].name));
            rpc_reply(stdout, id, 1, xs, NULL);
            continue;
        }
        if (!strcmp(cmd, "store")) {
            Val *out = v_dict();
            if (g_ctx.store && g_ctx.store->k == V_DICT) {
                for (long i = 0; i < g_ctx.store->u.d.n; i++) {
                    Val *c = g_ctx.store->u.d.v[i];
                    if (c->k == V_LIST) dict_put(out, g_ctx.store->u.d.k[i], v_int(c->u.l.n));
                }
            }
            rpc_reply(stdout, id, 1, out, NULL);
            continue;
        }
        err_set("F90", "0:0", "未知 cmd: %s", cmd);
        rpc_reply(stdout, id, 0, NULL, NULL);
    }
    free(line);
    if (g_ctx.store) store_save();
    return 0;
}

/* ================================================================== */
/* 内置测试：跑 trait.tests.json                                       */
/* ================================================================== */
typedef struct { const char *p; int ok; } Tj;

static int test_run(const char *path)
{
    char *src = read_file_text(path);
    if (!src) {
        fprintf(stderr, "trait: 找不到测试文件 %s\n", path);
        return 2;
    }
    Val *root = json_parse(src);
    free(src);
    if (!root || root->k != V_DICT) {
        fprintf(stderr, "trait: 测试文件不是 JSON 对象\n");
        return 2;
    }
    Val *cases = jget(root, "cases");
    if (!cases || cases->k != V_LIST) {
        fprintf(stderr, "trait: 缺少 cases\n");
        return 2;
    }
    int pass = 0, fail = 0, total = (int)cases->u.l.n;
    for (long i = 0; i < cases->u.l.n; i++) {
        Val *c = cases->u.l.v[i];
        char *name = jget_str(c, "name");
        Val *want_err = jget(c, "error");
        Val *want = jget(c, "want");
        Val *want_text = jget(c, "want_text");
        Val *obtenu = NULL;
        err_clear();
        if (jget(c, "call")) {
            char *prelude = jget_str(c, "prelude");
            Scope *sc = NULL;
            if (prelude) {
                Val *pv = eval_source(prelude, "<prelude>", &sc);
                (void)pv;
            }
            if (!sc) sc = scope_new(NULL);
            char *fname = jget_str(c, "call");
            Val *fn = scope_get(sc, fname);
            if (!fn || fn->k != V_FUN) {
                err_set("F90", "0:0", "nom inconnu: %s", fname);
            } else {
                Val *args = jget(c, "args");
                Val **av = NULL;
                long na = 0;
                if (args && args->k == V_LIST) {
                    na = args->u.l.n;
                    av = (Val **)xmalloc(sizeof(Val *) * (size_t)(na + 1));
                    for (long q = 0; q < na; q++) av[q] = args->u.l.v[q];
                }
                obtenu = call_fun(fn->u.fn, av, na, "<test>", NULL);
                free(av);
            }
        } else {
            char *s = jget_str(c, "src");
            obtenu = eval_source(s ? s : "", "<test>", NULL);
        }
        int ok = 0;
        if (g_err_set) {
            if (want_err && want_err->k == V_TEXT && g_err.code &&
                !strcmp(g_err.code, want_err->u.s.p)) ok = 1;
        } else if (want) {
            if (val_eq(obtenu ? obtenu : v_nil(), want)) ok = 1;
        } else if (want_text && want_text->k == V_TEXT) {
            char *t = text_of(obtenu);
            if (!strcmp(t, want_text->u.s.p)) ok = 1;
            free(t);
        } else {
            ok = 1;
        }
        if (ok) pass++;
        else {
            fail++;
            if (fail <= 20) {
                fprintf(stdout, "  FAIL %s: want=%s got=", name ? name : "?",
                        want_err ? "error" : "value");
                if (g_err_set) {
                    fprintf(stdout, "{\"faute\":{\"code\":\"%s\",\"lieu\":\"%s\"}}\n",
                            g_err.code ? g_err.code : "?", g_err.lieu);
                } else {
                    char *t = json_string(obtenu);
                    fprintf(stdout, "%s\n", t);
                    free(t);
                }
            }
        }
    }
    printf("trait: %d passed, %d failed (total %d)\n", pass, fail, total);
    return (fail == 0 && total > 0) ? 0 : 1;
}


/* ================================================================== */
/* 打包 --------------------------------------------------------------- */
/* ================================================================== */
static void ctx_reset(void)
{
    memset(&g_ctx, 0, sizeof g_ctx);
    g_ctx.out = stdout;
    g_ctx.last_module = NULL;
}

static void help(void)
{
    fputs(
        "TRAIT 3.0 解释器（C11 引擎，无宿主）\n"
        "\n"
        "用法：\n"
        "  trait.exe --help                     显示本帮助\n"
        "  trait.exe --version                  显示版本\n"
        "  trait.exe test [tests.json]          跑内置用例（默认同目录 trait.tests.json）\n"
        "  trait.exe run  <file.tra> [JSON]     求值模块；给 JSON 时再调 handle(JSON)\n"
        "  trait.exe call <file.tra> <fn> [JSON ...]  直接调用函数\n"
        "  trait.exe ast    <file.tra>          打印语法树（一行 JSON）\n"
        "  trait.exe tokens <file.tra>          打印记号流（每行一个 JSON）\n"
        "  trait.exe -e \"<源码>\"               求值一段源码，打印结果 JSON\n"
        "  type f.tra | trait.exe -             从标准输入读源码求值\n"
        "  trait.exe repl                       交互式 REPL（空行执行，Ctrl+D 退出）\n"
        "  trait.exe --server [--store <path>] [--root <dir>]\n"
        "                                       JSON-RPC 服务（每行一个请求）\n"
        "\n"
        "示例：\n"
        "  trait.exe run programs\\demo.tra\n"
        "  trait.exe call programs\\calc.tra handle \"{\\\"action\\\":\\\"ping\\\"}\"\n"
        "  trait.exe -e \"1 2 +·\"\n"
        "  trait.exe --server --store data.json --root .\n",
        stdout);
}

static void version(void)
{
    fputs("TRAIT 3.0.0 (engine c, C11, no host)\n", stdout);
}

/* 单文件求值（run） */
static int cmd_run(const char *file, const char *json_arg)
{
    char *src = read_file_text(file);
    if (!src) {
        fprintf(stderr, "trait: 找不到文件 %s\n", file);
        return 2;
    }
    Scope *sc = NULL;
    Val *r = eval_source(src, file, &sc);
    free(src);
    if (g_err_set) {
        print_error(stdout);
        return 1;
    }
    if (json_arg && *json_arg) {
        Val *arg = json_parse(json_arg);
        Val *fn = scope_get(sc, "handle");
        if (!fn || fn->k != V_FUN) {
            err_set("F90", "0:0", "模块没有 handle");
            print_error(stdout);
            return 1;
        }
        Val *av[1];
        av[0] = arg;
        err_clear();
        Val *out = call_fun(fn->u.fn, av, 1, "<run>", NULL);
        if (g_err_set) {
            print_error(stdout);
            return 1;
        }
        print_json(stdout, out);
        return 0;
    }
    print_json(stdout, r);
    return 0;
}

/* 直接调函数（call） */
static int cmd_call(int argc, char **argv)
{
    /* argv: [exe, "call", file, fn, JSON...] */
    if (argc < 4) {
        fprintf(stderr, "用法：trait.exe call <file.tra> <fn> [JSON ...]\n");
        return 2;
    }
    char *src = read_file_text(argv[2]);
    if (!src) {
        fprintf(stderr, "trait: 找不到文件 %s\n", argv[2]);
        return 2;
    }
    Scope *sc = NULL;
    Val *ignored = eval_source(src, argv[2], &sc);
    (void)ignored;
    free(src);
    if (g_err_set) {
        print_error(stdout);
        return 1;
    }
    Val *fn = scope_get(sc, argv[3]);
    if (!fn || fn->k != V_FUN) {
        err_set("F90", "0:0", "函数不存在: %s", argv[3]);
        print_error(stdout);
        return 1;
    }
    Val **av = (Val **)xmalloc(sizeof(Val *) * (size_t)(argc > 4 ? argc - 4 : 1));
    long na = 0;
    for (int i = 4; i < argc; i++) av[na++] = json_parse(argv[i]);
    err_clear();
    Val *r = call_fun(fn->u.fn, av, na, "<call>", NULL);
    free(av);
    if (g_err_set) {
        print_error(stdout);
        return 1;
    }
    print_json(stdout, r);
    return 0;
}

/* 分块：ast / tokens */
static int cmd_ast(const char *file)
{
    char *src = read_file_text(file);
    if (!src) {
        fprintf(stderr, "trait: 找不到文件 %s\n", file);
        return 2;
    }
    long nt = 0;
    Toks *ts = lex(src, &nt);
    free(src);
    if (!ts) { print_error(stdout); return 1; }
    Ps p;
    p.ts = ts;
    p.i = 0;
    long nb = 0;
    Node **body = parse_programme(&p, &nb);
    if (g_err_set) { print_error(stdout); return 1; }
    dump_body(body, nb);
    fputc('\n', stdout);
    return 0;
}

static int cmd_tokens(const char *file)
{
    char *src = read_file_text(file);
    if (!src) {
        fprintf(stderr, "trait: 找不到文件 %s\n", file);
        return 2;
    }
    long nt = 0;
    Toks *ts = lex(src, &nt);
    free(src);
    if (!ts) { print_error(stdout); return 1; }
    for (long i = 0; i < ts->n; i++) {
        Tok *t = &ts->v[i];
        const char *kind = "punct";
        if (t->k == T_SYM) kind = "symbole";
        else if (t->k == T_MOT) kind = "mot";
        else if (t->k == T_NOMBRE) kind = "nombre";
        else if (t->k == T_TEXTE) kind = "texte";
        else if (t->k == T_FIN) kind = "fin";
        printf("{\"type\":\"%s\",\"value\":", kind);
        if (t->s) {
            Sb b;
            sb_ini(&b);
            sb_addc(&b, '"');
            json_escape(&b, t->s, strlen(t->s));
            sb_addc(&b, '"');
            char *s = sb_take(&b);
            fputs(s, stdout);
            free(s);
        } else {
            printf("null");
        }
        printf(",\"line\":%d,\"col\":%d}\n", t->line, t->col);
    }
    return 0;
}

/* -e：求值一段源码 */
static int cmd_eval(const char *src)
{
    Val *r = eval_source(src, "<cli>", NULL);
    if (g_err_set) { print_error(stdout); return 1; }
    print_json(stdout, r);
    return 0;
}

/* repl */
static int cmd_repl(void)
{
    char line[4096];
    Sb buf;
    sb_ini(&buf);
    Scope *sc = scope_new(NULL);
    Val **pile = NULL;
    long np = 0;
    fputs("TRAIT repl — 一行代码一行，空行执行，Ctrl+D 退出。\n", stdout);
    for (;;) {
        fputs("trait> ", stdout);
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) break;
        size_t L = strlen(line);
        while (L > 0 && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = 0;
        if (L == 0) {
            if (buf.n == 0) continue;
            err_clear();
            long nt = 0;
            Toks *ts = lex(buf.p, &nt);
            if (ts) {
                Ps p;
                p.ts = ts;
                p.i = 0;
                long nb = 0;
                Node **body = parse_programme(&p, &nb);
                if (!g_err_set) {
                    g_ctx.depth = 0;
                    g_ctx.ret_flag = 0;
                    exec_body(body, nb, sc, &pile, &np);
                }
            }
            if (g_err_set) {
                fputs("⇒ ", stdout);
                print_error(stdout);
            } else {
                Val *r = np > 0 ? pile[np - 1] : v_nil();
                fputs("⇒ ", stdout);
                char *t = text_of(r);
                fputs(t, stdout);
                fputc('\n', stdout);
                free(t);
            }
            sb_ini(&buf);
            continue;
        }
        sb_adds(&buf, line);
        sb_addc(&buf, '\n');
    }
    free(buf.p);
    free(pile);
    return 0;
}


/* ------------------------------------------------------------------ */
/* Windows：argv 用 UTF-8 重建（否则命令行里的中文/·会被 ANSI 代码页破坏） */
/* ------------------------------------------------------------------ */
#ifdef _WIN32
static int g_argc = 0;
static char **g_argv = NULL;

static void argv_utf8(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    LPWSTR *w = CommandLineToArgvW(GetCommandLineW(), &g_argc);
    if (!w) { g_argc = argc; g_argv = argv; return; }
    g_argv = (char **)xmalloc(sizeof(char *) * (size_t)(g_argc + 1));
    for (int i = 0; i < g_argc; i++) {
        int n = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, NULL, 0, NULL, NULL);
        char *buf = (char *)xmalloc((size_t)(n > 0 ? n : 1));
        if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, buf, n, NULL, NULL);
        else buf[0] = 0;
        g_argv[i] = buf;
    }
    g_argv[g_argc] = NULL;
    LocalFree(w);
}
#endif


/* ------------------------------------------------------------------ */
/* 可执行程序所在目录（用于找默认的 trait.tests.json）                  */
/* ------------------------------------------------------------------ */
static char *exe_dir(void)
{
#ifdef _WIN32
    wchar_t wp[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, wp, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return xstrdup(".");
    wchar_t *slash = wcsrchr(wp, L'\\');
    if (slash) *slash = 0;
    int k = WideCharToMultiByte(CP_UTF8, 0, wp, -1, NULL, 0, NULL, NULL);
    if (k <= 0) return xstrdup(".");
    char *out = (char *)xmalloc((size_t)k);
    WideCharToMultiByte(CP_UTF8, 0, wp, -1, out, k, NULL, NULL);
    return out;
#else
    return xstrdup(".");
#endif
}

/* ------------------------------------------------------------------ */
/* 找默认的用例文件：先看可执行程序同级，再看 ../测试（开源目录布局） */
/* ------------------------------------------------------------------ */
static char *default_tests_path(void)
{
    static const char *rels[] = {
        "trait.tests.json",
        "测试/trait.tests.json",
        "../测试/trait.tests.json",
        "../trait.tests.json"
    };
    char *d = exe_dir();
    char buf[1024];
    for (size_t i = 0; i < sizeof rels / sizeof rels[0]; ++i) {
        snprintf(buf, sizeof buf, "%s/%s", d, rels[i]);
        FILE *f = tf_open(buf, "rb");
        if (f) { fclose(f); free(d); return xstrdup(buf); }
    }
    snprintf(buf, sizeof buf, "%s/trait.tests.json", d);
    free(d);
    return xstrdup(buf);
}


int main(int argc, char **argv)
{
    val_init();
    ctx_reset();
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
    argv_utf8(argc, argv);
    argc = g_argc;
    argv = g_argv;
#endif
    if (argc < 2) {
        help();
        return 0;
    }
    /* 全局选项：--store / --root */
    const char *store = NULL, *root = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--store") && i + 1 < argc) store = argv[++i];
        else if (!strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
    }
    g_ctx.store_path = (char *)store;
    g_ctx.root = (char *)(root ? root : ".");
    if (store) store_load();

    const char *cmd = argv[1];
    if (!strcmp(cmd, "--help") || !strcmp(cmd, "-h") || !strcmp(cmd, "help")) {
        help();
        return 0;
    }
    if (!strcmp(cmd, "--version") || !strcmp(cmd, "-v")) {
        version();
        return 0;
    }
    if (!strcmp(cmd, "test")) {
        char fallback[1024];
        const char *path;
        if (argc > 2 && argv[2][0] != '-') {
            path = argv[2];
        } else {
            char *found = default_tests_path();
            snprintf(fallback, sizeof fallback, "%s", found);
            free(found);
            path = fallback;
        }
        int rc = test_run(path);
        if (g_ctx.store) store_save();
        return rc;
    }
    if (!strcmp(cmd, "run")) {
        if (argc < 3) { fprintf(stderr, "用法：trait.exe run <file.tra> [JSON]\n"); return 2; }
        int rc = cmd_run(argv[2], argc > 3 ? argv[3] : NULL);
        if (g_ctx.store) store_save();
        return rc;
    }
    if (!strcmp(cmd, "call")) {
        int rc = cmd_call(argc, argv);
        if (g_ctx.store) store_save();
        return rc;
    }
    if (!strcmp(cmd, "ast")) {
        if (argc < 3) { fprintf(stderr, "用法：trait.exe ast <file.tra>\n"); return 2; }
        return cmd_ast(argv[2]);
    }
    if (!strcmp(cmd, "tokens")) {
        if (argc < 3) { fprintf(stderr, "用法：trait.exe tokens <file.tra>\n"); return 2; }
        return cmd_tokens(argv[2]);
    }
    if (!strcmp(cmd, "-e")) {
        if (argc < 3) { fprintf(stderr, "用法：trait.exe -e \"<源码>\"\n"); return 2; }
        /* 允许 shell 把带空格的源码拆成多个参数：重新用空格拼起来 */
        Sb sb;
        sb_ini(&sb);
        for (int i = 2; i < argc; i++) {
            if (i > 2) sb_addc(&sb, ' ');
            sb_adds(&sb, argv[i]);
        }
        char *src = sb_take(&sb);
        int rc = cmd_eval(src);
        free(src);
        if (g_ctx.store) store_save();
        return rc;
    }
    if (!strcmp(cmd, "-")) {
        char *src = read_all(stdin);
        if ((unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB &&
            (unsigned char)src[2] == 0xBF) memmove(src, src + 3, strlen(src + 3) + 1);
        int rc = cmd_eval(src);
        free(src);
        if (g_ctx.store) store_save();
        return rc;
    }
    if (!strcmp(cmd, "repl")) {
        return cmd_repl();
    }
    if (!strcmp(cmd, "--server")) {
        return run_server(store, root);
    }
    /* 兜底：把第一个参数当文件跑（`trait.exe f.tra`） */
    {
        char *src = read_file_text(cmd);
        if (src) {
            free(src);
            return cmd_run(cmd, argc > 2 ? argv[2] : NULL);
        }
    }
    fprintf(stderr, "trait: 未知命令 %s（用 --help 看用法）\n", cmd);
    return 2;
}
