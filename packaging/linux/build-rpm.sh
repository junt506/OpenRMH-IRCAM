#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# Builds the RPM (and source RPM) of the committed tree into build/rpm/, then runs rpmlint on them.
#   packaging/linux/build-rpm.sh            # needs rpm-build and the spec's BuildRequires installed
# The packages end up in build/rpm/RPMS/<arch>/ and build/rpm/SRPMS/. No root needed.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SPEC="$ROOT/packaging/linux/openrmh-ircam.spec"
for tool in git rpmbuild rpmspec; do
    command -v "$tool" >/dev/null || { echo "Missing $tool: sudo dnf install -y rpm-build git"; exit 1; }
done
# The package is made from the committed tree (git archive): refuse a changed one, whose changes would be left out.
if [[ -n "$(git -C "$ROOT" status --porcelain --untracked-files=no)" ]]; then
    echo "Uncommitted changes: commit (or stash) them first, the RPM is built from the last commit."
    exit 1
fi
VERSION=$(rpmspec -q --qf '%{version}\n' "$SPEC" | head -n1)
TOP="$ROOT/build/rpm"
rm -rf "$TOP"
mkdir -p "$TOP"/{SOURCES,SPECS,BUILD,RPMS,SRPMS}
git -C "$ROOT" archive --format=tar.gz --prefix="OpenRMH-IRCAM-$VERSION/" -o "$TOP/SOURCES/openrmh-ircam-$VERSION.tar.gz" HEAD
cp "$SPEC" "$TOP/SPECS/"
rpmbuild --define "_topdir $TOP" -ba "$TOP/SPECS/openrmh-ircam.spec"
if command -v rpmlint >/dev/null; then
    rpmlint -r "$ROOT/packaging/linux/openrmh-ircam.rpmlintrc" "$SPEC" "$TOP"/SRPMS/*.src.rpm "$TOP"/RPMS/*/openrmh-ircam-[0-9]*.rpm
fi
echo
echo "Built:"
ls -1 "$TOP"/RPMS/*/*.rpm "$TOP"/SRPMS/*.rpm
