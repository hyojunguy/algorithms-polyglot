#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- parser ---------------- */

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    char *err;
    size_t errsz;
    bool failed;
} Parser;

static void perr(Parser *p, const char *msg) {
    if (p->failed) return; /* keep first error */
    p->failed = true;
    if (p->err && p->errsz) snprintf(p->err, p->errsz, "json parse error at byte %zu: %s", p->pos, msg);
}

static int pk(Parser *p) { return p->pos < p->len ? (unsigned char)p->s[p->pos] : -1; }

static void skip_ws(Parser *p) {
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') p->pos++;
        else break;
    }
}

static JsonValue *jv_new(JsonType t) {
    JsonValue *v = calloc(1, sizeof(JsonValue));
    if (!v) { fprintf(stderr, "out of memory\n"); exit(1); }
    v->type = t;
    return v;
}

static JsonValue *parse_value(Parser *p);

static bool expect_lit(Parser *p, const char *lit) {
    size_t n = strlen(lit);
    if (p->pos + n > p->len || memcmp(p->s + p->pos, lit, n) != 0) return false;
    p->pos += n;
    return true;
}

static char *parse_raw_string(Parser *p) {
    /* assumes current char is '"' */
    p->pos++; /* skip opening quote */
    size_t cap = 16, len = 0;
    char *out = malloc(cap);
    if (!out) { fprintf(stderr, "out of memory\n"); exit(1); }
    for (;;) {
        if (p->pos >= p->len) { perr(p, "unterminated string"); free(out); return NULL; }
        unsigned char c = (unsigned char)p->s[p->pos];
        if (c == '"') { p->pos++; break; }
        if (c == '\\') {
            p->pos++;
            if (p->pos >= p->len) { perr(p, "unterminated escape"); free(out); return NULL; }
            char e = p->s[p->pos];
            char rep;
            switch (e) {
                case '"': rep = '"'; break;
                case '\\': rep = '\\'; break;
                case '/': rep = '/'; break;
                case 'b': rep = '\b'; break;
                case 'f': rep = '\f'; break;
                case 'n': rep = '\n'; break;
                case 'r': rep = '\r'; break;
                case 't': rep = '\t'; break;
                case 'u': {
                    /* \uXXXX: only need to cover the BMP shapes actually used
                     * by this project (plain identifiers/digits), so decode
                     * to a single byte when in ASCII range and otherwise
                     * emit '?' rather than a full UTF-16 surrogate pass. */
                    if (p->pos + 4 >= p->len) { perr(p, "bad unicode escape"); free(out); return NULL; }
                    unsigned int cp = 0;
                    for (int i = 1; i <= 4; i++) {
                        char h = p->s[p->pos + (size_t)i];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                        else { perr(p, "bad unicode escape"); free(out); return NULL; }
                    }
                    p->pos += 4;
                    rep = (cp < 0x80) ? (char)cp : '?';
                    break;
                }
                default:
                    perr(p, "bad escape");
                    free(out);
                    return NULL;
            }
            if (len + 1 >= cap) { cap *= 2; out = realloc(out, cap); }
            out[len++] = rep;
            p->pos++;
            continue;
        }
        if (len + 1 >= cap) { cap *= 2; out = realloc(out, cap); }
        out[len++] = (char)c;
        p->pos++;
    }
    out[len] = '\0';
    return out;
}

static JsonValue *parse_string(Parser *p) {
    char *s = parse_raw_string(p);
    if (!s) return NULL;
    JsonValue *v = jv_new(JSON_STRING);
    v->sval = s;
    return v;
}

static JsonValue *parse_number(Parser *p) {
    size_t start = p->pos;
    if (pk(p) == '-') p->pos++;
    if (pk(p) < '0' || pk(p) > '9') { perr(p, "invalid number"); return NULL; }
    while (pk(p) >= '0' && pk(p) <= '9') p->pos++;
    if (pk(p) == '.' || pk(p) == 'e' || pk(p) == 'E') {
        perr(p, "floating point numbers are not supported by the contract");
        return NULL;
    }
    char buf[32];
    size_t n = p->pos - start;
    if (n >= sizeof(buf)) { perr(p, "integer literal too long"); return NULL; }
    memcpy(buf, p->s + start, n);
    buf[n] = '\0';
    JsonValue *v = jv_new(JSON_INT);
    v->ival = strtoll(buf, NULL, 10);
    return v;
}

static JsonValue *parse_array(Parser *p) {
    p->pos++; /* '[' */
    JsonValue *v = jv_new(JSON_ARRAY);
    size_t cap = 4;
    v->items = malloc(cap * sizeof(JsonValue *));
    skip_ws(p);
    if (pk(p) == ']') { p->pos++; return v; }
    for (;;) {
        skip_ws(p);
        JsonValue *item = parse_value(p);
        if (p->failed) { json_free(item); json_free(v); return NULL; }
        if (v->item_count == cap) { cap *= 2; v->items = realloc(v->items, cap * sizeof(JsonValue *)); }
        v->items[v->item_count++] = item;
        skip_ws(p);
        int c = pk(p);
        if (c == ',') { p->pos++; continue; }
        if (c == ']') { p->pos++; break; }
        perr(p, "expected ',' or ']' in array");
        json_free(v);
        return NULL;
    }
    return v;
}

static JsonValue *parse_object(Parser *p) {
    p->pos++; /* '{' */
    JsonValue *v = jv_new(JSON_OBJECT);
    size_t cap = 4;
    v->keys = malloc(cap * sizeof(char *));
    v->vals = malloc(cap * sizeof(JsonValue *));
    skip_ws(p);
    if (pk(p) == '}') { p->pos++; return v; }
    for (;;) {
        skip_ws(p);
        if (pk(p) != '"') { perr(p, "expected string key"); json_free(v); return NULL; }
        char *key = parse_raw_string(p);
        if (p->failed) { free(key); json_free(v); return NULL; }
        skip_ws(p);
        if (pk(p) != ':') { perr(p, "expected ':' after key"); free(key); json_free(v); return NULL; }
        p->pos++;
        skip_ws(p);
        JsonValue *val = parse_value(p);
        if (p->failed) { free(key); json_free(val); json_free(v); return NULL; }
        if (v->pair_count == cap) {
            cap *= 2;
            v->keys = realloc(v->keys, cap * sizeof(char *));
            v->vals = realloc(v->vals, cap * sizeof(JsonValue *));
        }
        v->keys[v->pair_count] = key;
        v->vals[v->pair_count] = val;
        v->pair_count++;
        skip_ws(p);
        int c = pk(p);
        if (c == ',') { p->pos++; continue; }
        if (c == '}') { p->pos++; break; }
        perr(p, "expected ',' or '}' in object");
        json_free(v);
        return NULL;
    }
    return v;
}

static JsonValue *parse_value(Parser *p) {
    skip_ws(p);
    int c = pk(p);
    if (c == '{') return parse_object(p);
    if (c == '[') return parse_array(p);
    if (c == '"') return parse_string(p);
    if (c == 't') { if (expect_lit(p, "true")) { JsonValue *v = jv_new(JSON_BOOL); v->bval = true; return v; } perr(p, "invalid literal"); return NULL; }
    if (c == 'f') { if (expect_lit(p, "false")) { JsonValue *v = jv_new(JSON_BOOL); v->bval = false; return v; } perr(p, "invalid literal"); return NULL; }
    if (c == 'n') { if (expect_lit(p, "null")) return jv_new(JSON_NULL); perr(p, "invalid literal"); return NULL; }
    if (c == '-' || (c >= '0' && c <= '9')) return parse_number(p);
    perr(p, "unexpected character");
    return NULL;
}

JsonValue *json_parse(const char *text, size_t len, char *errbuf, size_t errbuf_sz) {
    Parser p = { .s = text, .len = len, .pos = 0, .err = errbuf, .errsz = errbuf_sz, .failed = false };
    JsonValue *v = parse_value(&p);
    if (p.failed) { json_free(v); return NULL; }
    skip_ws(&p);
    if (p.pos != p.len) {
        if (errbuf && errbuf_sz) snprintf(errbuf, errbuf_sz, "trailing data after JSON value at byte %zu", p.pos);
        json_free(v);
        return NULL;
    }
    return v;
}

void json_free(JsonValue *v) {
    if (!v) return;
    switch (v->type) {
        case JSON_STRING:
            free(v->sval);
            break;
        case JSON_ARRAY:
            for (size_t i = 0; i < v->item_count; i++) json_free(v->items[i]);
            free(v->items);
            break;
        case JSON_OBJECT:
            for (size_t i = 0; i < v->pair_count; i++) {
                free(v->keys[i]);
                json_free(v->vals[i]);
            }
            free(v->keys);
            free(v->vals);
            break;
        default:
            break;
    }
    free(v);
}

/* ---------------- accessors ---------------- */

bool json_is_array(const JsonValue *v) { return v && v->type == JSON_ARRAY; }
bool json_is_string(const JsonValue *v) { return v && v->type == JSON_STRING; }
bool json_is_int(const JsonValue *v) { return v && v->type == JSON_INT; }
bool json_is_bool(const JsonValue *v) { return v && v->type == JSON_BOOL; }
bool json_is_object(const JsonValue *v) { return v && v->type == JSON_OBJECT; }

const JsonValue *json_obj_get(const JsonValue *obj, const char *key) {
    if (!json_is_object(obj)) return NULL;
    for (size_t i = 0; i < obj->pair_count; i++) {
        if (strcmp(obj->keys[i], key) == 0) return obj->vals[i];
    }
    return NULL;
}

size_t json_arr_len(const JsonValue *v) { return json_is_array(v) ? v->item_count : 0; }
const JsonValue *json_arr_get(const JsonValue *v, size_t i) {
    if (!json_is_array(v) || i >= v->item_count) return NULL;
    return v->items[i];
}
int64_t json_int(const JsonValue *v) { return json_is_int(v) ? v->ival : 0; }
bool json_bool(const JsonValue *v) { return json_is_bool(v) ? v->bval : false; }
const char *json_str(const JsonValue *v) { return json_is_string(v) ? v->sval : ""; }

/* ---------------- writer ---------------- */

void jw_init(JsonWriter *w) {
    w->cap = 4096;
    w->len = 0;
    w->buf = malloc(w->cap);
    if (!w->buf) { fprintf(stderr, "out of memory\n"); exit(1); }
    w->buf[0] = '\0';
    w->depth = -1;
}

void jw_free(JsonWriter *w) { free(w->buf); w->buf = NULL; }
const char *jw_data(const JsonWriter *w) { return w->buf; }

static void jw_reserve(JsonWriter *w, size_t extra) {
    if (w->len + extra + 1 <= w->cap) return;
    while (w->len + extra + 1 > w->cap) w->cap *= 2;
    w->buf = realloc(w->buf, w->cap);
    if (!w->buf) { fprintf(stderr, "out of memory\n"); exit(1); }
}

static void jw_raw(JsonWriter *w, const char *s, size_t n) {
    jw_reserve(w, n);
    memcpy(w->buf + w->len, s, n);
    w->len += n;
    w->buf[w->len] = '\0';
}

static void jw_rawc(JsonWriter *w, char c) { jw_raw(w, &c, 1); }

void jw_sep(JsonWriter *w) {
    if (w->depth < 0) return;
    if (w->first[w->depth]) {
        w->first[w->depth] = false;
    } else {
        jw_rawc(w, ',');
    }
}

static void jw_push(JsonWriter *w) {
    w->depth++;
    if (w->depth >= JW_MAX_DEPTH) { fprintf(stderr, "json writer: nesting too deep\n"); exit(1); }
    w->first[w->depth] = true;
}

static void jw_pop(JsonWriter *w) { w->depth--; }

void jw_obj_begin(JsonWriter *w) { jw_rawc(w, '{'); jw_push(w); }
void jw_obj_end(JsonWriter *w) { jw_pop(w); jw_rawc(w, '}'); }
void jw_arr_begin(JsonWriter *w) { jw_rawc(w, '['); jw_push(w); }
void jw_arr_end(JsonWriter *w) { jw_pop(w); jw_rawc(w, ']'); }

void jw_key(JsonWriter *w, const char *key) {
    jw_rawc(w, '"');
    jw_raw(w, key, strlen(key));
    jw_raw(w, "\":", 2);
}

void jw_int(JsonWriter *w, int64_t v) {
    char buf[24];
    int n = snprintf(buf, sizeof(buf), "%lld", (long long)v);
    jw_raw(w, buf, (size_t)n);
}

void jw_bool(JsonWriter *w, bool v) {
    if (v) jw_raw(w, "true", 4);
    else jw_raw(w, "false", 5);
}

void jw_str(JsonWriter *w, const char *s) {
    jw_rawc(w, '"');
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        switch (c) {
            case '"': jw_raw(w, "\\\"", 2); break;
            case '\\': jw_raw(w, "\\\\", 2); break;
            case '\n': jw_raw(w, "\\n", 2); break;
            case '\r': jw_raw(w, "\\r", 2); break;
            case '\t': jw_raw(w, "\\t", 2); break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    int n = snprintf(buf, sizeof(buf), "\\u%04x", c);
                    jw_raw(w, buf, (size_t)n);
                } else {
                    jw_rawc(w, (char)c);
                }
        }
    }
    jw_rawc(w, '"');
}
