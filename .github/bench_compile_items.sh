#!/bin/sh
# Reports the time to compile implot_items.cpp, the file the shared item code lives in.
#
# Usage: .github/bench_compile_items.sh <imgui dir> [implot dir] [runs]
#   <imgui dir>   a Dear ImGui checkout (the one CI uses is ./imgui)
#   [implot dir]  the ImPlot sources to compile, default: the repository this script is in
#   [runs]        number of compiles, default 5
# Environment: CXX (default c++) and CXXFLAGS (default "-std=c++11 -O2", the compile options of the release CI build).
# Output: the min and mean wall time over the runs, in seconds. Compare the min between a base and a head checkout: the
# limit for a change that is meant to be free is about 5%.
set -e

if [ $# -lt 1 ]; then
    sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
fi
imgui=$1
implot=${2:-$(cd "$(dirname "$0")/.." && pwd)}
runs=${3:-5}
cxx=${CXX:-c++}
flags=${CXXFLAGS:--std=c++11 -O2}

best=
total=0
i=0
while [ "$i" -lt "$runs" ]; do
    start=$(date +%s.%N)
    $cxx $flags -I"$implot" -I"$imgui" -c "$implot/implot_items.cpp" -o /dev/null
    end=$(date +%s.%N)
    t=$(echo "$end - $start" | bc -l)
    total=$(echo "$total + $t" | bc -l)
    if [ -z "$best" ] || [ "$(echo "$t < $best" | bc -l)" = 1 ]; then
        best=$t
    fi
    i=$((i + 1))
done
printf 'implot_items.cpp (%s %s): min %.2f s, mean %.2f s over %d runs\n' "$cxx" "$flags" "$best" "$(echo "$total / $runs" | bc -l)" "$runs"
