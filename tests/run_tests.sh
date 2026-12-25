#!/bin/bash
# Build the Java runtime + tests, run each test on the real JVM and on fpjvm, compare stdout.
cd "$(dirname "$0")/.."
export JAVA_TOOL_OPTIONS=
rm -rf build; mkdir -p build/jdk build/vm
javac -nowarn -d build/jdk tests/T*.java 2>&1 | grep -v "^Picked up" 
javac -nowarn -XDstringConcat=inline --patch-module java.base=rt -d build/vm $(find rt -name '*.java') tests/T*.java 2>&1 | grep -v "^Picked up"
pass=0; fail=0
for f in tests/T*.java; do
  t=$(basename $f .java)
  HEAP=${HEAP:-4096}
  java -Dstdout.encoding=UTF-8 -Dfile.encoding=UTF-8 -cp build/jdk $t > build/$t.exp 2>/dev/null
  timeout 60 ${FPJVM:-./fpjvm} -cp build/vm -heap $HEAP $t > build/$t.got 2> build/$t.err
  if cmp -s build/$t.exp build/$t.got; then echo "PASS $t"; pass=$((pass+1)); else echo "FAIL $t"; fail=$((fail+1)); fi
done
echo "passed $pass, failed $fail"
