import java.util.function.Function;
import java.util.function.Supplier;

/**
 * A single dispatchable algorithm instance: {@code body} performs the timed
 * work per CONTRACT.md #3 and returns an internal result object; {@code
 * toOutput} converts that result into the JSON-ready "output" value
 * (untimed, since output serialization is excluded from ns per CONTRACT.md).
 */
final class Prepared {
    final Supplier<Object> body;
    final Function<Object, Object> toOutput;

    Prepared(Supplier<Object> body, Function<Object, Object> toOutput) {
        this.body = body;
        this.toOutput = toOutput;
    }
}
