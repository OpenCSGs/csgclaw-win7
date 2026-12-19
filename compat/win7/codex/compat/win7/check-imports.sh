#!/bin/sh
# Direct imports are resolved by the loader before Codex can report an error.
set -eu
imports=$("$1" --coff-imports "$2")
if printf '%s\n' "$imports" | grep -Ei '^[[:space:]]+(Name: (combase|api-ms-win-core-winrt[^ ]*)\.dll|Symbol: (ActivateAudioInterfaceAsync|Power(Unr|R)egisterSuspendResumeNotification|RoOriginateErrorW|RoGetActivationFactory|CoIncrementMTAUsage|ResizePseudoConsole|GetPackageFamilyName|GetPackageFullName|GetStagedPackagePathByFullName|FindPackagesByPackageFamily|IsApiSetImplemented|DeriveCapabilitySidsFromName) )'; then
    echo "Unsupported direct Win7 imports in $2" >&2
    exit 1
fi
