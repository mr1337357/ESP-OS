#!/bin/bash

ROLES=(coder1 coder2)
mapfile -t FILES < <(find main/ -name "*.c")

declare -A ROLE_PIDS

for FILE in "${FILES[@]}"; do
    F=$(basename ${FILE})
    if [[ -f "vibecode/${F%.*}.md" ]]
    then
        continue
    fi
    IDLE_ROLE=""
    while [ -z "$IDLE_ROLE" ]; do
        for ROLE in "${ROLES[@]}"; do
            PID=${ROLE_PIDS[$ROLE]}
            if [ -z "$PID" ] || ! kill -0 "$PID" 2>/dev/null; then
                IDLE_ROLE="$ROLE"
                break
            fi
        done
        if [ -z "$IDLE_ROLE" ]; then
            wait -n
        fi
    done

    ../mini_harness/mini_harness -c vibecode/home.json -r "$IDLE_ROLE" -p "read the file vibecode/memory_scan.md and follow the instructions for file $FILE" &
    ROLE_PIDS[$IDLE_ROLE]=$!
done

wait
