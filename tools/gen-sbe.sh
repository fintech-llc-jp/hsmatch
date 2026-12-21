#!/bin/bash
# Regenerates schema/generated/{cpp,java} from schema/hsmatch.xml with sbe-tool.
# Needs Java and the sbe-tool jar; the jar is NOT vendored and this script never
# downloads anything:   SBE_JAR=/path/to/sbe-all-1.42.1.jar tools/gen-sbe.sh
# (Generated with sbe-all 1.42.1. The generated C++ only needs the standard library.)
set -euo pipefail
cd "$(dirname "$0")/.."

if [ -z "${SBE_JAR:-}" ]; then
  echo "error: SBE_JAR is not set (path to sbe-all-*.jar); see tools/gen-sbe.sh" >&2
  exit 1
fi
if [ ! -f "$SBE_JAR" ]; then
  echo "error: SBE_JAR=$SBE_JAR does not exist" >&2
  exit 1
fi
JAVA="${JAVA:-java}"

for lang in Cpp Java; do
  out="schema/generated/$(echo "$lang" | tr '[:upper:]' '[:lower:]')"
  rm -rf "$out"
  mkdir -p "$out"
  "$JAVA" -Dsbe.output.dir="$out" -Dsbe.target.language="$lang" -jar "$SBE_JAR" schema/hsmatch.xml
done
echo "generated into schema/generated/{cpp,java}"
