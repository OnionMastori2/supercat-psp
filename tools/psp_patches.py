"""Small changes to the game's scripts for the PSP, applied before translation. Class name -> [(original text, replacement)]"""
PATCHES = {
    # no translucent touch arrows at the bottom of the screen
    'SoundHud': [('if(Utils.Slot.levelUnlocked[4] == false)', 'if(false)')],
}
def apply(name, src):
    for a, b in PATCHES.get(name, ()):
        if a not in src: raise SystemExit('patch for %s no longer matches; is this a different version of the game?' % name)
        src = src.replace(a, b)
    return src
