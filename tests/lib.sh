#!/usr/bin/env bash
# lib.sh - shared helpers for the trace tests (sourced, not run).
#
# A test follows one of the assignment's traces step by step. The
# transcript it writes is laid out like those traces:
#
#   ---- STEP 02 ----   A wakes and takes the long job.
#   Terminal 2:
#     $ ./client submit long.txt
#     ACCEPTED 1
#   Terminal 1:
#     A: PRINTING 1
#
# Terminal 1 shows the server lines printed during that step. After the
# steps come the automatic checks and the complete server log.

set -u

# init <version-dir> <transcript-file> <title> <show-copied-lines: yes|no>
init() {
    VDIR="$1"; TRANSCRIPT="$2"; TITLE="$3"; SHOW_COPIED="$4"
    cd "$VDIR" || exit 1
    make -s || exit 1
    rm -rf output                   # empty output directory
    rm -f missing.txt               # Trace 1 needs it not to exist
    SERVER_LOG="$(mktemp)"
    LOGPOS=0
    FAILS=0
    CHECKS=""
    OUT=""
    LAST=""
    CUR_TERM=""
    emit "$TITLE"
    emit "Fresh server, empty output directory, one second per line."
    emit "Commands run in Terminal 2 in the same directory as the server."
}

emit() { OUT+="$1"$'\n'; echo "$1"; }

# term <1|2>: print a "Terminal N:" heading unless that terminal is current.
term() {
    if [[ "$CUR_TERM" != "$1" ]]; then emit "Terminal $1:"; CUR_TERM="$1"; fi
}

# Print the server lines that appeared since the last call.
flush_server() {
    local lines
    lines="$(tail -n +"$((LOGPOS + 1))" "$SERVER_LOG")"
    LOGPOS=$(wc -l < "$SERVER_LOG")
    [[ "$SHOW_COPIED" == yes ]] || lines="$(grep -v 'Copied line' <<< "$lines")"
    if [[ -n "$lines" ]]; then
        term 1
        while IFS= read -r l; do emit "  $l"; done <<< "$lines"
    fi
}

# step <number> <note>
step() {
    flush_server
    emit ""
    emit "---- STEP $1 ----   $2"
    CUR_TERM=""
}

# run <command>: show it after "$ " (continuation lines indented) and run it.
# run_lines <commands>: several commands, each shown with its own "$ ",
# run together in one shell (needed for "&" and "wait").
run() { show_and_run "$1" no; }
run_lines() { show_and_run "$1" yes; }

show_and_run() {
    flush_server                    # server lines from before this command
    term 2
    local first=yes
    while IFS= read -r l; do
        if [[ $first == yes || $2 == yes ]]; then emit "  \$ $l"; first=no; else emit "    $l"; fi
    done <<< "$1"
    LAST="$(bash -c "$1" 2>&1)"
    [[ -n "$LAST" ]] && while IFS= read -r l; do emit "  $l"; done <<< "$LAST"
    return 0
}

# expect <text>: the last command must have printed exactly this.
expect() {
    if [[ "$LAST" == "$1" ]]; then
        CHECKS+="OK    output was: ${1//$'\n'/ | }"$'\n'
    else
        CHECKS+="FAIL  expected '${1//$'\n'/ | }', got '${LAST//$'\n'/ | }'"$'\n'
        FAILS=$((FAILS + 1))
    fi
}

# check <description> <command...>
check() {
    local what="$1"; shift
    if "$@"; then
        CHECKS+="OK    $what"$'\n'
    else
        CHECKS+="FAIL  $what"$'\n'; FAILS=$((FAILS + 1))
    fi
}

# wait_log <regex>: wait (max 90 s) until the server prints a matching line.
wait_log() {
    for _ in $(seq 1 900); do
        grep -q -- "$1" "$SERVER_LOG" && return 0
        sleep 0.1
    done
    CHECKS+="FAIL  server never printed '$1'"$'\n'; FAILS=$((FAILS + 1))
    return 1
}

# Start ./server exactly as in the traces (default delay: 1 s per line).
start_server() {
    term 1
    emit "  \$ ./server"
    ./server > "$SERVER_LOG" 2>&1 &
    SPID=$!
    wait_log "^READY pid=$SPID$"
}

# Count of server log lines matching a regex.
count_log() { grep -c -- "$1" "$SERVER_LOG"; }

# finish <name>: stop the server with Ctrl+C, write the transcript, report.
finish() {
    flush_server
    emit ""
    emit "---- Stop the server with Ctrl+C ----"
    CUR_TERM=""
    kill -INT "$SPID"
    wait "$SPID"
    flush_server
    check "server stopped cleanly after Ctrl+C" grep -q "^Server stopped.$" "$SERVER_LOG"
    emit ""
    emit "==== Automatic checks ===="
    while IFS= read -r l; do emit "$l"; done <<< "${CHECKS%$'\n'}"
    {
        printf '%s' "$OUT"
        echo
        echo "==== Complete server log (Terminal 1) ===="
        cat "$SERVER_LOG"
    } > "$TRANSCRIPT"
    rm -f "$SERVER_LOG"
    echo
    if [[ $FAILS -eq 0 ]]; then
        echo "ALL $1 CHECKS PASSED (transcript: ${TRANSCRIPT#"$ROOT"/})"
    else
        echo "$FAILS $1 CHECK(S) FAILED (transcript: ${TRANSCRIPT#"$ROOT"/})"
        exit 1
    fi
}
