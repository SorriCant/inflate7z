#!/bin/sh
# Environment: MOUNT_TOOL, SEVENZIP, SAMPLE_DIR and RUN_DIR (fresh, absolute paths).
set -eu
: "${RUN_DIR:?}" "${SAMPLE_DIR:?}" "${MOUNT_TOOL:?}" "${SEVENZIP:?}"
cd "$RUN_DIR"
mkdir -p mnt decoded
mount_pid=
unmount() {
    if mountpoint -q "$RUN_DIR/mnt"; then fusermount3 -u "$RUN_DIR/mnt"; fi
    if [ -n "$mount_pid" ]; then wait "$mount_pid"; mount_pid=; fi
}
trap unmount EXIT
mount_layer() {
    "$MOUNT_TOOL" "$SAMPLE_DIR/A.txt" "$1" "$RUN_DIR/mnt" 2>"$RUN_DIR/layer-$1.coverage" &
    mount_pid=$!
    i=0
    until mountpoint -q "$RUN_DIR/mnt"; do
        kill -0 "$mount_pid" || { cat "$RUN_DIR/layer-$1.coverage"; exit 1; }
        i=$((i+1)); [ "$i" -lt 100 ] || exit 1
        sleep .1
    done
}
mount_layer 3
cmp "$SAMPLE_DIR/A-layer3.7z" mnt/archive.7z
unmount
echo "layer3_reference_cmp=passed"
mount_layer 5
archive_size=$(stat -c %s mnt/archive.7z)
echo "layer5_archive_bytes=$archive_size"
test ! -e decoded/A.txt
date -u '+start=%FT%TZ'
/usr/bin/time -p "$SEVENZIP" x -y "$RUN_DIR/mnt/archive.7z" "-o$RUN_DIR/decoded"
date -u '+end=%FT%TZ'
cmp "$SAMPLE_DIR/A.txt" decoded/A.txt
sha256sum decoded/A.txt
unmount
grep -E "^final_covered=$archive_size total=$archive_size " layer-5.coverage
echo "verified=true"
