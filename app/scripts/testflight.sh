#!/usr/bin/env bash
# Archive the Ball Pit app (iOS/iPadOS + macOS) and upload both to TestFlight.
# Run on the Mac:
#   ASC_KEY_ID=… ASC_ISSUER_ID=… ASC_KEY_PATH=~/.appstoreconnect/private_keys/AuthKey_….p8 app/scripts/testflight.sh
# Options: --ios-only | --macos-only | --no-upload
set -euo pipefail
cd "$(dirname "$0")/.."
export DEVELOPER_DIR=${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}
: "${ASC_KEY_ID:?set ASC_KEY_ID}" "${ASC_ISSUER_ID:?set ASC_ISSUER_ID}" "${ASC_KEY_PATH:?set ASC_KEY_PATH}"
ASC_KEY_PATH="${ASC_KEY_PATH/#\~/$HOME}"
[[ -r "$ASC_KEY_PATH" ]] || { echo "API key file not readable: $ASC_KEY_PATH" >&2; exit 1; }

ios=1 mac=1 upload=1
for a in "$@"; do case "$a" in
  --ios-only) mac=0 ;; --macos-only) ios=0 ;; --no-upload) upload=0 ;;
  *) echo "unknown option $a" >&2; exit 2 ;; esac; done

# Unattended signing: unlock the shared build keychain (same as OpenMates scripts/apple_testflight_release.py).
kc="$HOME/Library/Keychains/openmates-build.keychain-db"
pwfile="$HOME/.config/openmates/apple-build-keychain-password"
if [[ -f "$kc" && -s "$pwfile" ]]; then
  kcpw="$(cat "$pwfile")"
  security unlock-keychain -p "$kcpw" "$kc"
  security set-keychain-settings -lut 21600 "$kc"
  security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$kcpw" "$kc" >/dev/null
  unset kcpw
  echo "== build keychain unlocked"
else
  echo "== no build keychain/password file: signing with the login keychain (may prompt)"
fi

build=$(date +%Y%m%d%H%M)
out="build/testflight-$build"
mkdir -p "$out"
auth=(-authenticationKeyPath "$ASC_KEY_PATH" -authenticationKeyID "$ASC_KEY_ID" -authenticationKeyIssuerID "$ASC_ISSUER_ID")
xcodegen generate >/dev/null

cat > "$out/ExportOptions.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>method</key><string>app-store-connect</string>
  <key>destination</key><string>$( ((upload)) && echo upload || echo export )</string>
  <key>teamID</key><string>Z9B2YFKN2X</string>
  <key>signingStyle</key><string>automatic</string>
  <key>manageAppVersionAndBuildNumber</key><false/>
</dict></plist>
PLIST

release() { # scheme destination name
  echo "== archive $3 (build $build)"
  xcodebuild -project BallPit.xcodeproj -scheme "$1" -configuration Release -destination "$2" \
    -archivePath "$out/$3.xcarchive" -allowProvisioningUpdates "${auth[@]}" \
    CURRENT_PROJECT_VERSION="$build" archive > "$out/$3-archive.log" 2>&1 \
    || { grep -E "error:" "$out/$3-archive.log" | head -20; echo "archive failed: $out/$3-archive.log" >&2; exit 1; }
  echo "== export/upload $3"
  xcodebuild -exportArchive -archivePath "$out/$3.xcarchive" -exportOptionsPlist "$out/ExportOptions.plist" \
    -exportPath "$out/$3-export" -allowProvisioningUpdates "${auth[@]}" > "$out/$3-export.log" 2>&1 \
    || { grep -E "error|Error" "$out/$3-export.log" | head -20; echo "export failed: $out/$3-export.log" >&2; exit 1; }
  grep -E "Upload succeeded|EXPORT SUCCEEDED|Uploaded" "$out/$3-export.log" | tail -2
}
((ios)) && release BallPit "generic/platform=iOS" ios
((mac)) && release BallPit_macOS "generic/platform=macOS" macos
echo "done: build $build ($out)"
