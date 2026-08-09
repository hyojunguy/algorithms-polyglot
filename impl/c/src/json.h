/* Minimal JSON parser + writer. Handles exactly the shapes used by
 * spec/SCHEMAS.md: objects, arrays, signed integers, strings, booleans,
 * null. No floating point (the contract forbids floats on the wire). */
#ifndef JSON_H
#define JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    JSON_NULL,
    JSON_BOOL,
    JSON_INT,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} JsonType;

typedef struct JsonValue JsonValue;

struct JsonValue {
    JsonType type;
    bool bval;
    int64_t ival;
    char *sval;        /* owned, NUL-terminated; JSON_STRING */
    JsonValue **items;  /* owned; JSON_ARRAY */
    size_t item_count;
    char **keys;        /* owned strings; JSON_OBJECT */
    JsonValue **vals;    /* owned; JSON_OBJECT, parallel to keys */
    size_t pair_count;
};

/* Parses `text` (len bytes, need not be NUL-terminated). On syntax error
 * returns NULL and writes a message into errbuf. Caller owns the returned
 * tree and must call json_free on it. */
JsonValue *json_parse(const char *text, size_t len, char *errbuf, size_t errbuf_sz);
void json_free(JsonValue *v);

/* Accessors. `json_obj_get` returns NULL if `obj` is not an object or the
 * key is absent. The `json_is_*` family never dereferences NULL. */
bool json_is_array(const JsonValue *v);
bool json_is_string(const JsonValue *v);
bool json_is_int(const JsonValue *v);
bool json_is_bool(const JsonValue *v);
bool json_is_object(const JsonValue *v);
const JsonValue *json_obj_get(const JsonValue *obj, const char *key);
size_t json_arr_len(const JsonValue *v);
const JsonValue *json_arr_get(const JsonValue *v, size_t i);
int64_t json_int(const JsonValue *v);
bool json_bool(const JsonValue *v);
const char *json_str(const JsonValue *v);

/* ---- Writer ---- */

#define JW_MAX_DEPTH 64

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    bool first[JW_MAX_DEPTH];
    int depth; /* -1 = nothing open yet */
} JsonWriter;

void jw_init(JsonWriter *w);
void jw_free(JsonWriter *w);
const char *jw_data(const JsonWriter *w); /* NUL-terminated view into buf */

/* Call before writing any item that occupies a slot in the *current*
 * container: an object key, or an array element. Do not call it for the
 * value that immediately follows jw_key - that value is not a separate
 * "slot", the key already claimed it. */
void jw_sep(JsonWriter *w);

void jw_obj_begin(JsonWriter *w);
void jw_obj_end(JsonWriter *w);
void jw_arr_begin(JsonWriter *w);
void jw_arr_end(JsonWriter *w);
void jw_key(JsonWriter *w, const char *key);
void jw_int(JsonWriter *w, int64_t v);
void jw_bool(JsonWriter *w, bool v);
void jw_str(JsonWriter *w, const char *s);

#endif /* JSON_H */
