#!/usr/bin/env python3
"""Decode Foley_Cloth S10A slots for the AEMS cloth_trick class.

Usage: python -B tools/prepare_player_cloth_audio.py GAME_DATA VGMSTREAM_CLI OUTPUT_ROOT
GAME_DATA contains audio/audiofiles.big. OUTPUT_ROOT must stay under private/.
The output is private/game-audio/cloth-tricks/<slot>.wav.
"""
import prepare_player_trick_audio as prepare

prepare.BANK = "Foley_Cloth.abk"

if __name__ == "__main__":
    prepare.main()
