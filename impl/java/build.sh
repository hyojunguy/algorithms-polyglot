#!/usr/bin/env bash
# Builds the Java runner with strict lint gates per spec/CONTRACT.md #7.
set -euo pipefail

cd "$(dirname "$0")"

: "${JAVA_RELEASE:=17}"

# Bare `javac` is whatever PATH happens to hold, and on a machine whose PATH JDK is
# older than JAVA_RELEASE this fails at build time — or worse, a stale `classes/` from
# an earlier build survives and the conformance gate runs against it. tools/conformance.py
# already knows how to find a JDK >= 17; ask it rather than growing a second, drifting
# copy of that search here. `javac` sits next to `java` in every JDK layout.
if [ -z "${JAVAC:-}" ]; then
  _java=$(python3 -c 'import sys; sys.path.insert(0, "../../tools"); \
import conformance; print(conformance.java_launcher())' 2>/dev/null || echo java)
  JAVAC="${_java%/java}/javac"
  [ -x "$JAVAC" ] || JAVAC=javac
fi

mkdir -p classes
"$JAVAC" -Xlint:all -Werror --release "$JAVA_RELEASE" -d classes src/*.java

echo "Build OK -> classes/ (run: java -cp classes Runner --algo <id> --input <path.json>)"
