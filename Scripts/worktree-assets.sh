#!/bin/sh
# Fills Content/ and SourceArt/ in a worktree from the main checkout's copies,
# so nothing is downloaded. Run it from anywhere inside the worktree.
set -e

cd "$(git rev-parse --show-toplevel)"
git_dir=$(cd "$(git rev-parse --git-dir)" && pwd)
common_dir=$(cd "$(git rev-parse --git-common-dir)" && pwd)

if [ "$git_dir" = "$common_dir" ]; then
	echo "This is the main checkout: its submodules are already there." >&2
	exit 1
fi

for module in Content SourceArt; do
	git submodule update --init --reference "$common_dir/modules/$module" "$module"
done
