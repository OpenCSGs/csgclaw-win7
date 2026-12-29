#!/bin/sh
# Kylin V10's Fcitx GTK bridge works via XWayland even when the compositor
# doesn't provide a compatible text input protocol to native Electron.
if [ "$XDG_SESSION_TYPE" = wayland ] && [ -n "$DISPLAY" ]; then
    case "${GTK_IM_MODULE:-${XMODIFIERS:-$QT_IM_MODULE}}" in
        fcitx|@im=fcitx)
            use_x11=yes
            for arg do
                case "$arg" in
                    --ozone-platform|--ozone-platform=*) use_x11=no; break ;;
                    --) break ;;
                esac
            done
            if [ "$use_x11" = yes ]; then
                set -- --ozone-platform=x11 "$@"
            fi
            ;;
    esac
fi

bindir=$(dirname "$(readlink -f "$0")")
exec "$bindir/../lib/opencsg-csgclaw-desktop/CSGClaw" "$@"
