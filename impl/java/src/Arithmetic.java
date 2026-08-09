import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.function.Function;
import java.util.function.Supplier;

/** karatsuba / fast-exponentiation — spec/SCHEMAS.md "arithmetic". */
final class Arithmetic {
    private Arithmetic() {
    }

    // ---------------------------------------------------------------
    // karatsuba — hand-rolled base-10 digit-array multiply, no BigInteger.
    // ---------------------------------------------------------------

    private static final int SCHOOLBOOK_THRESHOLD = 32;

    static Prepared prepareKaratsuba(Object input) {
        Map<String, Object> in = Json.asObject(input);
        String xs = Json.asString(Json.get(in, "x"));
        String ys = Json.asString(Json.get(in, "y"));
        Supplier<Object> body = () -> {
            long[] a = toDigitsLittleEndian(xs);
            long[] b = toDigitsLittleEndian(ys);
            long[] raw = multiply(a, b);
            return carryNormalize(raw);
        };
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("product", digitsToString((long[]) r));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static long[] toDigitsLittleEndian(String s) {
        int n = s.length();
        long[] d = new long[n];
        for (int i = 0; i < n; i++) {
            d[i] = s.charAt(n - 1 - i) - '0';
        }
        return d;
    }

    // Classic divide-and-conquer karatsuba over "raw" (not yet carried)
    // coefficient arrays; a single carry pass at the very end resolves any
    // transient negative/overflowing coefficients produced by the z1
    // subtraction step.
    private static long[] multiply(long[] a, long[] b) {
        int n = Math.max(a.length, b.length);
        if (n <= SCHOOLBOOK_THRESHOLD || a.length == 0 || b.length == 0) {
            return schoolbook(a, b);
        }
        int m = (n + 1) / 2;
        long[] a0 = slice(a, 0, Math.min(m, a.length));
        long[] a1 = slice(a, Math.min(m, a.length), a.length);
        long[] b0 = slice(b, 0, Math.min(m, b.length));
        long[] b1 = slice(b, Math.min(m, b.length), b.length);

        long[] z0 = multiply(a0, b0);
        long[] z2 = multiply(a1, b1);
        long[] z1 = subtract(subtract(multiply(add(a0, a1), add(b0, b1)), z0), z2);

        long[] result = new long[a.length + b.length + 1];
        addInto(result, z0, 0);
        addInto(result, z1, m);
        addInto(result, z2, 2 * m);
        return result;
    }

    private static long[] schoolbook(long[] a, long[] b) {
        long[] r = new long[a.length + b.length + 1];
        for (int i = 0; i < a.length; i++) {
            if (a[i] == 0) {
                continue;
            }
            for (int j = 0; j < b.length; j++) {
                r[i + j] += a[i] * b[j];
            }
        }
        return r;
    }

    private static long[] slice(long[] a, int from, int to) {
        if (from >= to) {
            return new long[0];
        }
        return Arrays.copyOfRange(a, from, to);
    }

    private static long[] add(long[] a, long[] b) {
        long[] r = new long[Math.max(a.length, b.length)];
        for (int i = 0; i < a.length; i++) {
            r[i] += a[i];
        }
        for (int i = 0; i < b.length; i++) {
            r[i] += b[i];
        }
        return r;
    }

    private static long[] subtract(long[] a, long[] b) {
        long[] r = new long[Math.max(a.length, b.length)];
        for (int i = 0; i < a.length; i++) {
            r[i] += a[i];
        }
        for (int i = 0; i < b.length; i++) {
            r[i] -= b[i];
        }
        return r;
    }

    private static void addInto(long[] dest, long[] src, int offset) {
        for (int i = 0; i < src.length; i++) {
            dest[offset + i] += src[i];
        }
    }

    private static long[] carryNormalize(long[] raw) {
        long[] r = Arrays.copyOf(raw, raw.length + 2);
        long carry = 0;
        for (int i = 0; i < r.length; i++) {
            long v = r[i] + carry;
            r[i] = Math.floorMod(v, 10L);
            carry = Math.floorDiv(v, 10L);
        }
        return r;
    }

    private static String digitsToString(long[] digits) {
        int end = digits.length - 1;
        while (end > 0 && digits[end] == 0) {
            end--;
        }
        StringBuilder sb = new StringBuilder(end + 1);
        for (int i = end; i >= 0; i--) {
            sb.append((char) ('0' + digits[i]));
        }
        return sb.toString();
    }

    // ---------------------------------------------------------------
    // fast-exponentiation — iterative binary exponentiation, mod < 2^31 so
    // plain 64-bit multiplication of two reduced operands never overflows.
    // ---------------------------------------------------------------

    static Prepared prepareFastExponentiation(Object input) {
        Map<String, Object> in = Json.asObject(input);
        long base = Json.asLong(Json.get(in, "base"));
        long exp = Json.asLong(Json.get(in, "exp"));
        long mod = Json.asLong(Json.get(in, "mod"));
        Supplier<Object> body = () -> modPow(base, exp, mod);
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("result", (Long) r);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static long modPow(long base, long exp, long mod) {
        long b = ((base % mod) + mod) % mod;
        long result = 1L % mod;
        long e = exp;
        while (e > 0) {
            if ((e & 1L) == 1L) {
                result = (result * b) % mod;
            }
            b = (b * b) % mod;
            e >>= 1;
        }
        return result;
    }
}
