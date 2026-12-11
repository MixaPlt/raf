#!/bin/sh
# The editor lock: one Unreal editor runs at a time, and the lock names the
# checkout whose editor it is. Only that checkout's session launches, drives
# (Unreal MCP, PIE) and closes it; an editor no lock covers is the user's.
# Run it from inside your checkout. Mac only so far.
#
#   status               the lock, open editors and Unreal MCP's port
#   take [--force] why   take the lock for this checkout; --force takes another
#                        checkout's while its editor is closed (on the user's word)
#   release              give it back; your editor, if open, becomes the user's
#   check [--hook]       succeed if you hold the lock and Unreal MCP's port is
#                        your editor's; --hook reads the directory from a
#                        Claude Code hook's input and blocks the call (exit 2)
#
# The lock is raf-editor.lock in the git folder all worktrees share.

EDITOR_BINARY=/UnrealEditor.app/Contents/MacOS/UnrealEditor
MCP_PORT=8000
# How long a lock lasts from its last take while its editor is closed, so the holder can rebuild and relaunch.
GRACE_SECONDS=600

command=$1
[ $# -gt 0 ] && shift

if [ "$(uname)" != Darwin ]; then
	# Nothing is checked elsewhere yet, so the Unreal MCP hook lets calls through.
	[ "$command" = check ] && exit 0
	echo "editor-lock.sh works only on the Mac so far." >&2
	exit 1
fi

dir=
if [ "$command" = check ] && [ "$1" = --hook ]; then
	dir=$(tr -d '\n' | sed -n 's/.*"cwd" *: *"\([^"]*\)".*/\1/p')
fi
# From inside Content/ or SourceArt/, the checkout is the submodule's superproject.
me=$(git -C "$dir" rev-parse --show-superproject-working-tree 2>/dev/null)
[ -n "$me" ] || me=$(git -C "$dir" rev-parse --show-toplevel 2>/dev/null)
if [ -z "$me" ]; then
	echo "editor-lock.sh: not inside a git checkout." >&2
	exit 1
fi
lock="$(git -C "$me" rev-parse --path-format=absolute --git-common-dir)/raf-editor.lock"

# "<pid> <project>" per open editor: a process running the editor's program (a shell whose
# command names it isn't one), minus -game runs and commandlets.
list_editors() {
	ps -axww -o pid= -o comm= | while read -r pid program; do
		case "$program" in *"$EDITOR_BINARY") ;; *) continue ;; esac
		line=$(ps -ww -o command= -p "$pid")
		case "$line " in *" -game "* | *" -run="*) continue ;; esac
		project=$(printf '%s\n' "$line" | grep -o '/[^ ]*\.uproject' | head -n 1)
		echo "$pid ${project:-?}"
	done
}
editors=$(list_editors)

holder= since= purpose=
if [ -f "$lock" ]; then
	holder=$(sed -n 's/^holder=//p' "$lock")
	since=$(sed -n 's/^since=//p' "$lock")
	purpose=$(sed -n 's/^for=//p' "$lock")
fi

# The PIDs of the editors open on checkout $1.
editor_pids() {
	printf '%s\n' "$editors" | while read -r pid project; do
		if [ "$project" = "$1/Raf.uproject" ]; then echo "$pid"; fi
	done
}

mcp_owner() {
	lsof -nP -iTCP:"$MCP_PORT" -sTCP:LISTEN -t 2>/dev/null | head -n 1
}

# Why the lock no longer counts; nothing while it does.
stale_reason() {
	if [ ! -d "$holder" ]; then
		echo "its checkout is gone"
	elif [ -z "$(editor_pids "$holder")" ]; then
		case $since in
		'' | *[!0-9]*) echo "it has no time" ;;
		*) if [ $(($(date +%s) - since)) -ge $GRACE_SECONDS ]; then
			echo "its editor is closed and the lock is over $((GRACE_SECONDS / 60)) minutes old"
		fi ;;
		esac
	fi
}

describe() {
	echo "held by $holder since $(date -r "$since" '+%H:%M' 2>/dev/null) for: $purpose"
}

status() {
	echo "You: $me"
	if [ -z "$holder" ]; then
		echo "Lock: free"
	else
		reason=$(stale_reason)
		echo "Lock: $(describe)${reason:+ (stale: $reason)}"
	fi
	printf '%s\n' "$editors" | while read -r pid project; do
		[ -n "$pid" ] || continue
		if [ -n "$holder" ] && [ "$project" = "$holder/Raf.uproject" ]; then
			echo "Editor $pid: $project (the lock's)"
		else
			echo "Editor $pid: $project (no lock: the user's)"
		fi
	done
	owner=$(mcp_owner)
	echo "Unreal MCP port $MCP_PORT: ${owner:+process }${owner:-free}"
}

take() {
	force=
	if [ "$1" = --force ]; then
		force=1
		shift
	fi
	if [ -z "$*" ]; then
		echo 'editor-lock.sh: say why: take "<why>".' >&2
		exit 1
	fi
	if [ -n "$holder" ] && [ "$holder" != "$me" ] && [ -z "$force" ] && [ -z "$(stale_reason)" ]; then
		echo "The editor lock is $(describe)." >&2
		exit 1
	fi
	others=$(printf '%s\n' "$editors" | while read -r pid project; do
		if [ -n "$pid" ] && [ "$project" != "$me/Raf.uproject" ]; then printf '%s (process %s) ' "$project" "$pid"; fi
	done)
	if [ -n "$others" ]; then
		echo "Another checkout's editor is open, and only one runs at a time: ${others% }." >&2
		exit 1
	fi
	printf 'holder=%s\nsince=%s\nfor=%s\n' "$me" "$(date +%s)" "$*" >"$lock.$$" && mv -f "$lock.$$" "$lock" || exit 1
	echo "You hold the editor lock."
}

release() {
	if [ -z "$holder" ]; then
		echo "The editor lock is free."
		return
	fi
	if [ "$holder" != "$me" ]; then
		echo "The editor lock isn't yours: it's $(describe)." >&2
		exit 1
	fi
	rm -f "$lock"
	echo "Released the editor lock."
	if [ -n "$(editor_pids "$me")" ]; then
		echo "Your editor stays open and is the user's now."
	fi
}

check() {
	if [ "$holder" != "$me" ]; then
		echo "Only the editor lock's holder uses Unreal MCP, and you don't hold it (AGENTS.md, Editor lock). See Scripts/editor-lock.sh status." >&2
		exit 2
	fi
	owner=$(mcp_owner)
	if [ -z "$owner" ]; then
		echo "No editor serves Unreal MCP on port $MCP_PORT yet." >&2
		exit 2
	fi
	if ! editor_pids "$me" | grep -qx "$owner"; then
		echo "Unreal MCP's port $MCP_PORT is process $owner's, not your editor's. See Scripts/editor-lock.sh status." >&2
		exit 2
	fi
}

case $command in
status) status ;;
take) take "$@" ;;
release) release ;;
check) check ;;
*)
	echo 'Usage: editor-lock.sh status | take [--force] "<why>" | release | check [--hook]' >&2
	exit 1
	;;
esac
