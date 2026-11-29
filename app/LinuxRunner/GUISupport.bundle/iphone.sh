#!/bin/sh
# iphone: use this iPhone from Linux (LinuxRunner). Requests go to the app
# through LinuxRunner's support folder; the app performs them and answers.
#   iphone notify "Title" ["Message"]   iOS notification
#   iphone haptic [light|medium|heavy|success|warning|error]
#   iphone battery                       level and charging state
#   iphone open URL                      open a web, mail, phone or maps link
#   iphone share FILE                    share sheet (AirDrop, Messages, Files…)
#   iphone copy [TEXT]                   to the iOS clipboard (stdin if no TEXT)
#   iphone paste                         print the iOS clipboard
#   iphone torch on|off                  flashlight
#   iphone say TEXT                      speak with the iOS voice
#   iphone photo FILE.jpg                take a photo with the camera
#   iphone device                        model, iOS version, battery, memory
set -u
dir=/home/mobile/Downloads/.linuxrunner/gui/iphone-requests
usage() { sed -n '4,15p' "$0" | sed 's/^# \{0,1\}//'; }
[ $# -ge 1 ] || { usage; exit 2; }
command=$1; shift
case "$command" in
    help|-h|--help) usage; exit 0;;
    notify|haptic|battery|open|share|copy|paste|torch|say|photo|device) ;;
    *) echo "iphone: unknown command '$command' (iphone help)" >&2; exit 2;;
esac
[ -d "$dir" ] && [ -w "$dir" ] || { echo 'iphone: the iPhone bridge is not available (open LinuxRunner, or update it)' >&2; exit 1; }
id=$(date +%s)-$$-$(od -An -N4 -tx1 /dev/urandom 2>/dev/null | tr -d ' \n')
request="$dir/$id"
{
    echo "command=$command"
    case "$command" in
        notify) echo "title=${1:-Linux}"; printf '%s' "${2:-}" > "$request.text";;
        haptic) echo "style=${1:-medium}";;
        open) [ $# -ge 1 ] || { echo 'iphone open URL' >&2; exit 2; }; printf '%s' "$1" > "$request.text";;
        share)
            [ -f "${1:-}" ] || { echo "iphone share: no such file: ${1:-}" >&2; exit 2; }
            echo "name=$(basename "$1")"; cp "$1" "$request.payload" || exit 1;;
        copy) if [ $# -ge 1 ]; then printf '%s' "$*" > "$request.text"; else cat > "$request.text"; fi;;
        torch) case "${1:-}" in on|off) echo "state=$1";; *) echo 'iphone torch on|off' >&2; exit 2;; esac;;
        say) [ $# -ge 1 ] || { echo 'iphone say TEXT' >&2; exit 2; }; printf '%s' "$*" > "$request.text";;
        photo) [ $# -ge 1 ] || { echo 'iphone photo FILE.jpg' >&2; exit 2; };;
    esac
} > "$request.tmp" || { rm -f "$request.tmp" "$request.text" "$request.payload"; exit 1; }
mv "$request.tmp" "$request.req"
# Share sheets and the camera wait for the user; the rest answer at once.
case "$command" in share|photo) limit=300;; *) limit=30;; esac
i=0
while [ ! -f "$request.res" ]; do
    [ $i -lt $((limit * 10)) ] || { rm -f "$request.req" "$request.text" "$request.payload"; echo 'iphone: no answer from LinuxRunner (is it in the foreground?)' >&2; exit 1; }
    sleep 0.1; i=$((i + 1))
done
status=$(sed -n 's/^status=//p' "$request.res")
sed -n 's/^output=//p' "$request.res"
if [ "$command" = photo ] && [ "$status" = ok ] && [ -f "$request.photo" ]; then
    cp "$request.photo" "$1" && echo "saved $1"
fi
[ "$command" != paste ] || [ ! -f "$request.text" ] || cat "$request.text"
error=$(sed -n 's/^error=//p' "$request.res")
rm -f "$request.res" "$request.text" "$request.payload" "$request.photo"
[ "$status" = ok ] || { echo "iphone: ${error:-failed}" >&2; exit 1; }
