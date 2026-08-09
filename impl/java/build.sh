#!/usr/bin/env bash
# Builds the Java runner with strict lint gates per spec/CONTRACT.md #7.
set -euo pipefail

cd "$(dirname "$0")"

: "${JAVAC:=javac}"
: "${JAVA_RELEASE:=17}"

mkdir -p classes
"$JAVAC" -Xlint:all -Werror --release "$JAVA_RELEASE" -d classes src/*.java

echo "Build OK -> classes/ (run: java -cp classes Runner --algo <id> --input <path.json>)"
