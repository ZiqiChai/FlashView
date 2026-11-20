#!/usr/bin/env bash
# Exercise the actual install rules with the enabled and disabled builds.
set -euo pipefail
enabled_build=$(realpath "$1")
plain_build=$(realpath "$2")
project_dir=$(cd "$(dirname "$0")/.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
prefix="$scratch/Flash View"
service="$prefix/share/dbus-1/services/org.gnome.NautilusPreviewer.service"

cmake --install "$enabled_build" --prefix "$prefix"
test -x "$prefix/bin/flashview"
test -f "$prefix/share/applications/flashview.desktop"
test -f "$prefix/share/icons/hicolor/scalable/apps/flashview.svg"
grep -Fx "Exec='$prefix/bin/flashview' --previewer" "$service"
grep -Fx "$service" "$enabled_build/install_manifest.txt"

# Packages must stage files under DESTDIR without baking it into Exec.
DESTDIR="$scratch/package" cmake --install "$enabled_build" --prefix "/opt/Flash View"
grep -Fx "Exec='/opt/Flash View/bin/flashview' --previewer" \
    "$scratch/package/opt/Flash View/share/dbus-1/services/org.gnome.NautilusPreviewer.service"

cmake --install "$plain_build" --prefix "$prefix"
test ! -e "$service"
cat > "$service" <<'LEGACY'
[D-BUS Service]
Name=org.gnome.NautilusPreviewer
Exec=/usr/local/bin/flashview --previewer
LEGACY
cmake --install "$plain_build" --prefix "$prefix"
test ! -e "$service"

cmake --install "$enabled_build" --prefix "$prefix"
"$project_dir/install.sh" --uninstall --prefix "$prefix"
test ! -e "$service"

cat > "$scratch/other.service" <<'PROVIDER'
[D-BUS Service]
Name=org.gnome.NautilusPreviewer
Exec=/usr/libexec/sushi
PROVIDER
cp "$scratch/other.service" "$service"
for build in "$enabled_build" "$plain_build"; do
    cmake --install "$build" --prefix "$prefix"
    cmp "$scratch/other.service" "$service"
done
"$project_dir/install.sh" --uninstall --prefix "$prefix"
cmp "$scratch/other.service" "$service"
