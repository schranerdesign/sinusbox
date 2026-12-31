#!/bin/bash
# Sinusbox launcher for PortMaster (ArkOS, ROCKNIX, muOS, Knulli, CrossMix, TrimUI and others).
# Copy this file and the sinusbox/ folder into the ports folder of your firmware.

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

GAMEDIR="/$directory/ports/sinusbox"
# Some firmwares keep ports elsewhere: fall back to the folder next to this script.
[ -x "$GAMEDIR/sinusbox" ] || GAMEDIR="$(cd "$(dirname "$0")" && pwd)/sinusbox"
cd "$GAMEDIR" || exit 1
mkdir -p "$GAMEDIR/data"
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

# The button layout for this device, as PortMaster knows it. Quit with MENU > QUIT SINUSBOX.
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
export SINUSBOX_FULLSCREEN=1

command -v pm_platform_helper >/dev/null && pm_platform_helper "$GAMEDIR/sinusbox"
./sinusbox "$GAMEDIR/data"
command -v pm_finish >/dev/null && pm_finish
