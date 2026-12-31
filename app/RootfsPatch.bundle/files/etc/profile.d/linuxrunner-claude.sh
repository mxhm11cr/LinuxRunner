# LinuxRunner: start Claude Code in its classic renderer unless the user chose.
# Its full-screen renderer draws on the alternate screen, which has no
# scrollback, so touch scrolling can only move it by whole rows. This writes the
# setting once, when there is no settings file yet; /tui fullscreen changes it.
claude() {
    (
        unset -f claude
        dir="${CLAUDE_CONFIG_DIR:-$HOME/.claude}"
        command -v claude >/dev/null 2>&1 && [ ! -e "$dir/settings.json" ] && [ ! -L "$dir/settings.json" ] &&
            mkdir -p "$dir" && printf '{\n  "tui": "default"\n}\n' > "$dir/settings.json"
    ) 2>/dev/null
    command claude "$@"
}
