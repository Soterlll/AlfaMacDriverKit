#!/bin/sh

set -eu

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 /path/to/AlfaMacDriver.app /path/to/output-directory" >&2
    exit 64
fi

script_directory=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
project_root=$(dirname -- "$script_directory")
application=$1
output_directory=$2

if [ ! -d "$application" ]; then
    echo "Application bundle not found: $application" >&2
    exit 66
fi

info_plist="$application/Contents/Info.plist"
version=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$info_plist")
build=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$info_plist")

if [ "$version" != "0.7.0" ] || [ "$build" != "126" ]; then
    echo "Unexpected application version: $version ($build)" >&2
    exit 65
fi

PYTHONDONTWRITEBYTECODE=1 python3 \
    "$project_root/Tools/verify_signed_app.py" \
    --local-ad-hoc "$application"
codesign --verify --deep --strict --verbose=2 "$application"

for resource in LICENSE THIRD_PARTY_NOTICES.md COPYING.LIB LICENCE.mediatek; do
    if [ ! -s "$application/Contents/Resources/$resource" ]; then
        echo "Required license resource is missing: $resource" >&2
        exit 65
    fi
done

mkdir -p "$output_directory"
archive_name="AlfaMacDriver-${version}-${build}-developer-preview.zip"
archive="$output_directory/$archive_name"
checksum="$output_directory/$archive_name.sha256"

if [ -e "$archive" ] || [ -e "$checksum" ]; then
    echo "Refusing to overwrite an existing release artifact." >&2
    exit 73
fi

COPYFILE_DISABLE=1 ditto -c -k --norsrc --keepParent "$application" "$archive"
(
    cd "$output_directory"
    shasum -a 256 "$archive_name" > "$archive_name.sha256"
)

echo "Developer Preview package created:"
echo "$archive"
echo "$checksum"
