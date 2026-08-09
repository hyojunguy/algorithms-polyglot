import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Minimal JSON parser/emitter covering exactly the shapes used by this
 * benchmark: objects, arrays, strings, integers, booleans and null.
 * No third-party libraries per CONTRACT.md.
 */
final class Json {
    private Json() {
    }

    // ---------------------------------------------------------------
    // Parsing
    // ---------------------------------------------------------------

    static Object parse(String text) {
        Parser p = new Parser(text);
        p.skipWs();
        Object v = p.parseValue();
        p.skipWs();
        if (!p.atEnd()) {
            throw new JsonException("trailing content after JSON value");
        }
        return v;
    }

    private static final class Parser {
        private final String s;
        private int i;
        private final int n;

        Parser(String s) {
            this.s = s;
            this.i = 0;
            this.n = s.length();
        }

        boolean atEnd() {
            return i >= n;
        }

        void skipWs() {
            while (i < n) {
                char c = s.charAt(i);
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                    i++;
                } else {
                    break;
                }
            }
        }

        char peek() {
            if (i >= n) {
                throw new JsonException("unexpected end of input");
            }
            return s.charAt(i);
        }

        char next() {
            if (i >= n) {
                throw new JsonException("unexpected end of input");
            }
            return s.charAt(i++);
        }

        void expect(char c) {
            char got = next();
            if (got != c) {
                throw new JsonException("expected '" + c + "' but got '" + got + "'");
            }
        }

        Object parseValue() {
            skipWs();
            char c = peek();
            switch (c) {
                case '{':
                    return parseObject();
                case '[':
                    return parseArray();
                case '"':
                    return parseString();
                case 't':
                    expectLiteral("true");
                    return Boolean.TRUE;
                case 'f':
                    expectLiteral("false");
                    return Boolean.FALSE;
                case 'n':
                    expectLiteral("null");
                    return null;
                default:
                    return parseNumber();
            }
        }

        void expectLiteral(String lit) {
            if (i + lit.length() > n || !s.regionMatches(i, lit, 0, lit.length())) {
                throw new JsonException("invalid literal at position " + i);
            }
            i += lit.length();
        }

        Map<String, Object> parseObject() {
            expect('{');
            LinkedHashMap<String, Object> m = new LinkedHashMap<>();
            skipWs();
            if (peek() == '}') {
                i++;
                return m;
            }
            while (true) {
                skipWs();
                if (peek() != '"') {
                    throw new JsonException("expected string key");
                }
                String key = parseString();
                skipWs();
                expect(':');
                Object val = parseValue();
                m.put(key, val);
                skipWs();
                char c = next();
                if (c == '}') {
                    break;
                }
                if (c != ',') {
                    throw new JsonException("expected ',' or '}'");
                }
            }
            return m;
        }

        List<Object> parseArray() {
            expect('[');
            ArrayList<Object> list = new ArrayList<>();
            skipWs();
            if (peek() == ']') {
                i++;
                return list;
            }
            while (true) {
                Object val = parseValue();
                list.add(val);
                skipWs();
                char c = next();
                if (c == ']') {
                    break;
                }
                if (c != ',') {
                    throw new JsonException("expected ',' or ']'");
                }
            }
            return list;
        }

        String parseString() {
            expect('"');
            StringBuilder sb = new StringBuilder();
            while (true) {
                char c = next();
                if (c == '"') {
                    break;
                }
                if (c == '\\') {
                    char e = next();
                    switch (e) {
                        case '"':
                            sb.append('"');
                            break;
                        case '\\':
                            sb.append('\\');
                            break;
                        case '/':
                            sb.append('/');
                            break;
                        case 'b':
                            sb.append('\b');
                            break;
                        case 'f':
                            sb.append('\f');
                            break;
                        case 'n':
                            sb.append('\n');
                            break;
                        case 'r':
                            sb.append('\r');
                            break;
                        case 't':
                            sb.append('\t');
                            break;
                        case 'u':
                            if (i + 4 > n) {
                                throw new JsonException("bad unicode escape");
                            }
                            int cp = Integer.parseInt(s.substring(i, i + 4), 16);
                            i += 4;
                            sb.append((char) cp);
                            break;
                        default:
                            throw new JsonException("bad escape: \\" + e);
                    }
                } else {
                    sb.append(c);
                }
            }
            return sb.toString();
        }

        Object parseNumber() {
            int start = i;
            if (peek() == '-') {
                i++;
            }
            while (i < n && isDigit(s.charAt(i))) {
                i++;
            }
            boolean isFloat = false;
            if (i < n && s.charAt(i) == '.') {
                isFloat = true;
                i++;
                while (i < n && isDigit(s.charAt(i))) {
                    i++;
                }
            }
            if (i < n && (s.charAt(i) == 'e' || s.charAt(i) == 'E')) {
                isFloat = true;
                i++;
                if (i < n && (s.charAt(i) == '+' || s.charAt(i) == '-')) {
                    i++;
                }
                while (i < n && isDigit(s.charAt(i))) {
                    i++;
                }
            }
            String tok = s.substring(start, i);
            if (tok.isEmpty() || tok.equals("-")) {
                throw new JsonException("invalid number at position " + start);
            }
            if (isFloat) {
                return Double.parseDouble(tok);
            }
            try {
                return Long.parseLong(tok);
            } catch (NumberFormatException ex) {
                return Double.parseDouble(tok);
            }
        }

        private boolean isDigit(char c) {
            return c >= '0' && c <= '9';
        }
    }

    // ---------------------------------------------------------------
    // Emitting (keys sorted ascending, no whitespace, per CONTRACT.md #4.1)
    // ---------------------------------------------------------------

    static String write(Object v) {
        StringBuilder sb = new StringBuilder();
        writeValue(sb, v);
        return sb.toString();
    }

    private static void writeValue(StringBuilder sb, Object v) {
        if (v == null) {
            sb.append("null");
        } else if (v instanceof Map) {
            writeObject(sb, (Map<?, ?>) v);
        } else if (v instanceof List) {
            writeArray(sb, (List<?>) v);
        } else if (v instanceof String) {
            writeString(sb, (String) v);
        } else if (v instanceof Boolean) {
            sb.append(((Boolean) v) ? "true" : "false");
        } else if (v instanceof Long || v instanceof Integer) {
            sb.append(v.toString());
        } else {
            throw new IllegalArgumentException("cannot serialize value of type " + v.getClass());
        }
    }

    private static void writeObject(StringBuilder sb, Map<?, ?> m) {
        List<String> keys = new ArrayList<>();
        for (Object k : m.keySet()) {
            keys.add((String) k);
        }
        Collections.sort(keys);
        sb.append('{');
        boolean first = true;
        for (String k : keys) {
            if (!first) {
                sb.append(',');
            }
            first = false;
            writeString(sb, k);
            sb.append(':');
            writeValue(sb, m.get(k));
        }
        sb.append('}');
    }

    private static void writeArray(StringBuilder sb, List<?> list) {
        sb.append('[');
        boolean first = true;
        for (Object v : list) {
            if (!first) {
                sb.append(',');
            }
            first = false;
            writeValue(sb, v);
        }
        sb.append(']');
    }

    private static void writeString(StringBuilder sb, String s) {
        sb.append('"');
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '"':
                    sb.append("\\\"");
                    break;
                case '\\':
                    sb.append("\\\\");
                    break;
                case '\n':
                    sb.append("\\n");
                    break;
                case '\r':
                    sb.append("\\r");
                    break;
                case '\t':
                    sb.append("\\t");
                    break;
                default:
                    if (c < 0x20) {
                        sb.append(String.format("\\u%04x", (int) c));
                    } else {
                        sb.append(c);
                    }
            }
        }
        sb.append('"');
    }

    // ---------------------------------------------------------------
    // Extraction helpers
    // ---------------------------------------------------------------

    @SuppressWarnings("unchecked")
    static Map<String, Object> asObject(Object o) {
        if (!(o instanceof Map)) {
            throw new JsonException("expected object, got " + describe(o));
        }
        return (Map<String, Object>) o;
    }

    @SuppressWarnings("unchecked")
    static List<Object> asArray(Object o) {
        if (!(o instanceof List)) {
            throw new JsonException("expected array, got " + describe(o));
        }
        return (List<Object>) o;
    }

    static Object get(Map<String, Object> m, String key) {
        if (!m.containsKey(key)) {
            throw new JsonException("missing key: " + key);
        }
        return m.get(key);
    }

    static long asLong(Object o) {
        if (o instanceof Long) {
            return (Long) o;
        }
        if (o instanceof Double) {
            double d = (Double) o;
            if (d == Math.floor(d) && !Double.isInfinite(d)) {
                return (long) d;
            }
        }
        throw new JsonException("expected integer, got " + describe(o));
    }

    static int asInt(Object o) {
        return (int) asLong(o);
    }

    static String asString(Object o) {
        if (!(o instanceof String)) {
            throw new JsonException("expected string, got " + describe(o));
        }
        return (String) o;
    }

    static boolean asBoolean(Object o) {
        if (!(o instanceof Boolean)) {
            throw new JsonException("expected boolean, got " + describe(o));
        }
        return (Boolean) o;
    }

    static long[] toLongArray(Object o) {
        List<Object> l = asArray(o);
        long[] r = new long[l.size()];
        for (int i = 0; i < r.length; i++) {
            r[i] = asLong(l.get(i));
        }
        return r;
    }

    static List<Object> longArrayToJson(long[] a) {
        List<Object> l = new ArrayList<>(a.length);
        for (long v : a) {
            l.add(v);
        }
        return l;
    }

    static List<Object> intArrayToJson(int[] a) {
        List<Object> l = new ArrayList<>(a.length);
        for (int v : a) {
            l.add((long) v);
        }
        return l;
    }

    private static String describe(Object o) {
        return o == null ? "null" : o.getClass().getSimpleName();
    }
}

final class JsonException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    JsonException(String msg) {
        super(msg);
    }
}
