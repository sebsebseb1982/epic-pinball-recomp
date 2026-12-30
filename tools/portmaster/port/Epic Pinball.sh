#!/bin/bash
# PORTMASTER WIP: epic-pinball-wip.zip, Epic Pinball.sh
# Native engine reconstruction; original game data is required. Experimental.

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source "$controlfolder/control.txt"
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/epic-pinball"
CONFDIR="$GAMEDIR/conf"
status=0

if ! mkdir -p "$GAMEDIR/data" "$CONFDIR"; then
  pm_message "Could not create the Epic Pinball data/configuration directories."
  status=1
elif ! cd "$GAMEDIR"; then
  pm_message "Could not enter ports/epic-pinball. See the PortMaster log."
  status=1
else
  : > "$GAMEDIR/log.txt"
  exec > >(tee -a "$GAMEDIR/log.txt") 2>&1

  export XDG_DATA_HOME="$CONFDIR"
  export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

  if ! chmod +x "$GAMEDIR/epic-pinball.aarch64" "$GAMEDIR/epic-data.aarch64"; then
    pm_message "Could not mark the Epic Pinball AArch64 executables as runnable."
    status=1
  elif ! "$GAMEDIR/epic-pinball.aarch64" --version; then
    pm_message "Epic Pinball does not start on this system. See ports/epic-pinball/log.txt."
    status=1
  elif ! "$GAMEDIR/epic-data.aarch64" --check-data "$GAMEDIR/data"; then
    pm_message "Copy your own complete, supported Epic Pinball files to ports/epic-pinball/data. See log.txt."
    status=1
  else
    # Only the exit hotkey of the system (M + Start on muOS): the game reads the
    # controller itself. Never add -c: gptokeyb would then also type keys.
    $GPTOKEYB "epic-pinball.aarch64" &
    # Its status means nothing: on muOS it is often 1 although all is well.
    pm_platform_helper "$GAMEDIR/epic-pinball.aarch64"
    "$GAMEDIR/epic-pinball.aarch64" --data "$GAMEDIR/data" --saves "$CONFDIR" --fullscreen
    status=$?
    if [ "$status" -ne 0 ]; then
      pm_message "Epic Pinball exited with an error. See ports/epic-pinball/log.txt."
    fi
  fi
fi

pm_finish
exit "$status"
