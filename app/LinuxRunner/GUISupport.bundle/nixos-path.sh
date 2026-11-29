# NixOS keeps commands in Nix profiles, not /usr/bin: the system's
# (/run/current-system/sw), the setuid wrappers and the system-wide default
# profile where LinuxRunner's desktop packages are installed with nix-env.
# Sourced by the support entry scripts; does nothing on other distributions.
if [ -d /run/current-system/sw/bin ]; then
    case ":$PATH:" in
        *:/run/current-system/sw/bin:*) ;;
        *) PATH="/run/wrappers/bin:/nix/var/nix/profiles/default/bin:/run/current-system/sw/bin:$PATH"; export PATH;;
    esac
    # Menus, icons, launchers and menu definitions of profile packages (as
    # NixOS's /etc/profile sets).
    case ":${XDG_DATA_DIRS:-}:" in
        *:/nix/var/nix/profiles/default/share:*) ;;
        *) XDG_DATA_DIRS="/nix/var/nix/profiles/default/share:/run/current-system/sw/share${XDG_DATA_DIRS:+:$XDG_DATA_DIRS}"; export XDG_DATA_DIRS;;
    esac
    case ":${XDG_CONFIG_DIRS:-}:" in
        *:/nix/var/nix/profiles/default/etc/xdg:*) ;;
        *) XDG_CONFIG_DIRS="/nix/var/nix/profiles/default/etc/xdg:/etc/xdg${XDG_CONFIG_DIRS:+:$XDG_CONFIG_DIRS}"; export XDG_CONFIG_DIRS;;
    esac
fi
