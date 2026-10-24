# Writes src/Game/beasts.hpp and src/Client/beastlooks.inl: every beast's numbers, drops and model (boxes from
# tools/beast_model.py's quad). Run: python tools/generate_beasts.py . [N]  (N: only the first N beasts, as the commit
# that added the N-th had them). The species numbers are the order of B: the first ones by level, then each one added
# later after them, never moved (they go over the network).
import sys, json, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from beast_model import quad, T, X
BE = X("boss_eye")
MEAT, FE, CH, LE, BONE, WOOL, PEARL = 54, 1, 0, 3, 53, 52, 24
OPAL, JADE, TOPAZ, SAPPH, EMER, RUBY, DIAM, AMETH, OBSID, SUN = range(103, 113)
STEEL, SILVER, MITHRIL, TUNG, ASTRAL = 68, 69, 70, 71, 72
LOOT = {0: "raw chicken", 1: "feathers", 3: "leather", 53: "bones", 52: "wool", 54: "raw meat", 24: "pearl", 103: "uncut opal", 104: "uncut jade", 105: "uncut red topaz",
        43: "arrows", 152: "healing potion", 172: "greater healing potion", 186: "super healing potion", 285: "wyrmbone bow",
        74: "steel sword", 75: "silver sword", 76: "mithril sword", 77: "tungstenite sword", 78: "astralite sword",
        205: "steel dagger", 207: "mithril dagger", 208: "tungstenite dagger", 209: "astralite dagger", 215: "steel spear", 217: "mithril spear", 218: "tungstenite spear", 219: "astralite spear",
        225: "steel warhammer", 227: "mithril warhammer", 228: "tungstenite warhammer", 229: "astralite warhammer", 67: "bronze bar",
        106: "uncut sapphire", 107: "uncut emerald", 108: "uncut ruby", 109: "uncut diamond", 110: "uncut amethyst", 111: "uncut obsidian", 112: "uncut sunstone",
        68: "steel bar", 69: "silver bar", 70: "mithril bar", 71: "tungstenite bar", 72: "astralite bar"}
S, N, A = "Skittish", "Neutral", "Aggressive"
B = []
def beast(key, name, chim, level, temper, land, herd, walk, run, voice, drops, model, about):
    B.append(dict(key=key, name=name, chim=chim, level=level, temper=temper, land=land, herd=herd, walk=walk, run=run, voice=voice, drops=drops, model=model, about=about))
def h(o): return ("head", o[0], o[1], o[2], o[3])
# --- the animals and chimeras, by level ---
beast("rabbit", "rabbit", False, 2, S, "Grass", (2, 4), 0.5, 5.5, "Small", [(MEAT, 1, 1, 100), (LE, 1, 1, 40), (BONE, 1, 1, 20)],
      quad(L=.28, H=.18, W=.16, leg=.06, legT=.05, coat=T("grey"), head=(.13, .13, .11), headUp=.02, ears=(.04, .14, .03, T("grey")), tail=(.05, .06, .06, T("white"), .02), eyes=X("chicken_eye")),
      "grey rabbit, long ears, white scut")
beast("turkey", "wild turkey", False, 3, S, "Forest", (3, 5), 0.6, 4.0, "Bird", [(FE, 2, 4, 100), (CH, 1, 2, 100)],
      quad(L=.45, H=.35, W=.3, leg=.28, legT=.04, coat=T("darkbrown"), legTex=T("pink"), head=(.09, .1, .08), headTex=T("blue"), neck=.08, neckUp=.18, snout=(.05, .03, .04, X("eagle_beak")), biped=True,
           tail=(.08, .4, .4, T("brown"), .15), extra=[("front", (-.01, -.08, 0), (.03, .09, .03), T("red"), False)], eyes=X("chicken_eye")),
      "bronze bird, blue head, red wattle, fanned tail")
beast("hare", "arctic hare", False, 4, S, "Snow", (1, 3), 0.55, 6.0, "Small", [(MEAT, 1, 1, 100), (LE, 1, 1, 50)],
      quad(L=.36, H=.22, W=.18, leg=.08, legT=.06, coat=T("white"), head=(.15, .15, .12), headUp=.03, ears=(.04, .16, .03, T("white")), tail=(.05, .06, .06, T("white"), .02), eyes=X("chicken_eye"),
           extra=[("head", (-.02, .23, .04), (.045, .03, .035), T("black"), True)]),
      "white hare, black ear tips")
beast("armadillo", "armadillo", False, 5, S, "Hot", (1, 2), 0.4, 3.0, "Small", [(MEAT, 1, 1, 100), (LE, 1, 2, 60)],
      quad(L=.45, H=.22, W=.26, leg=.07, legT=.06, coat=T("bark"), belly=T("pink"), head=(.12, .1, .1), headTex=T("pink"), snout=(.08, .05, .05, T("pink")), ears=(.03, .06, .02, T("pink")),
           tail=(.25, .05, .05, T("bark"), -.05), extra=[("body", (0, .12, 0), (.4, .04, .27), T("grey"), False)]),
      "banded grey shell, pink snout")
beast("fox", "red fox", False, 6, S, "Forest", (1, 2), 0.7, 6.0, "Howl", [(MEAT, 1, 1, 100), (LE, 1, 2, 100)],
      quad(L=.55, H=.26, W=.2, leg=.22, legT=.06, coat=T("orange"), legTex=T("black"), belly=T("white"), head=(.18, .16, .16), snout=(.12, .07, .08, T("white")), ears=(.05, .09, .03, T("black")),
           tail=(.4, .12, .12, T("orange"), .05), extra=[("body", (-.7, .1, 0), (.1, .1, .1), T("white"), False)]),
      "orange, black socks, white-tipped brush")
beast("roedeer", "roe deer", False, 8, S, "Forest", (2, 4), 0.7, 6.5, "Bleat", [(MEAT, 2, 3, 100), (LE, 1, 1, 100), (BONE, 1, 1, 50)],
      quad(L=.85, H=.38, W=.3, leg=.5, legT=.07, coat=T("rust"), belly=T("cream"), head=(.22, .2, .17), neck=.12, neckUp=.25, snout=(.08, .09, .1, T("darkbrown")), ears=(.05, .12, .03, T("rust")),
           tail=(.05, .08, .08, T("white"), .08), hoof=T("hoof"), extra=[("head", (-.02, .17, .06), (.03, .16, .03), T("ivory"), True)]),
      "russet, slender legs, short spike antlers")
beast("porcupine", "porcupine", False, 9, N, "Forest", (1, 2), 0.4, 2.5, "Small", [(FE, 2, 5, 100), (MEAT, 1, 1, 100)],
      quad(L=.5, H=.28, W=.3, leg=.08, legT=.07, coat=T("darkbrown"), head=(.15, .14, .14), snout=(.06, .07, .07, T("darkgrey")), tail=(.12, .1, .1, T("quill"), 0),
           extra=[("body", (-.05, .18, 0), (.55, .2, .36), T("quill"), False), ("body", (-.2, .3, 0), (.3, .12, .24), T("quill"), False)]),
      "low brown body under a banded quill coat")
beast("peacock", "peacock", False, 10, S, "Grass", (2, 4), 0.6, 4.5, "Bird", [(FE, 4, 7, 100), (CH, 1, 1, 100)],
      quad(L=.45, H=.3, W=.25, leg=.35, legT=.035, coat=T("blue"), legTex=T("grey"), head=(.09, .09, .08), neck=.05, neckUp=.25, snout=(.05, .03, .03, X("eagle_beak")), biped=True, eyes=X("chicken_eye"),
           extra=[("head", (0, .09, 0), (.02, .08, .04), T("blue"), False), ("body", (-.6, -.08, 0), (.8, .05, .4), T("green"), False), ("body", (-.32, .32, 0), (.06, .6, .75), T("teal"), False)]),
      "blue body, crest, green train and teal fan")
beast("tarpan", "tarpan", False, 12, S, "Grass", (3, 6), 1.0, 7.0, "Neigh", [(MEAT, 2, 4, 100), (LE, 1, 2, 100), (BONE, 1, 1, 50)],
      quad(L=1.3, H=.55, W=.45, leg=.75, legT=.12, coat=T("tan"), legTex=T("darkbrown"), belly=T("cream"), head=(.42, .24, .22), neck=.3, neckUp=.35, headUp=.05, mane=T("darkbrown"),
           ears=(.05, .1, .04, T("tan")), tail=(.12, .5, .12, T("darkbrown"), -.15), snout=(.1, .16, .18, T("darkgrey")), hoof=T("hoof")),
      "dun wild horse, dark mane, legs and tail")
beast("jackal", "jackal", False, 14, A, "Hot", (2, 4), 0.8, 5.8, "Howl", [(MEAT, 1, 1, 100), (LE, 1, 1, 100), (BONE, 1, 1, 100)],
      quad(L=.65, H=.28, W=.2, leg=.32, legT=.06, coat=T("sand"), legTex=T("tan"), belly=T("cream"), head=(.2, .16, .15), snout=(.13, .07, .08, T("tan")), ears=(.05, .13, .03, T("tan")),
           tail=(.3, .08, .08, T("darkgrey"), -.05), extra=[("body", (0, .15, 0), (.5, .06, .18), T("darkgrey"), False)]),
      "sandy, big ears, dark saddle")
beast("thornlop", "Thornlop", True, 15, A, "Forest", (1, 2), 0.6, 6.0, "Small", [(FE, 2, 4, 100), (MEAT, 1, 1, 100), (BONE, 1, 1, 100), (OPAL, 1, 1, 15)],
      quad(L=.42, H=.26, W=.22, leg=.1, legT=.07, coat=T("rust"), head=(.17, .16, .14), ears=(.04, .16, .03, T("rust")), eyes=BE, tail=(.06, .07, .07, T("white"), .02),
           extra=[("body", (-.05, .14, 0), (.36, .14, .26), T("quill"), False), ("head", (-.03, .13, .05), (.025, .14, .025), X("boss_antler"), True), ("head", (-.03, .2, .09), (.025, .025, .1), X("boss_antler"), True)]),
      "hare + stag antlers + porcupine quills")
beast("warthog", "warthog", False, 16, N, "Hot", (2, 4), 0.6, 4.5, "Grunt", [(MEAT, 2, 3, 100), (LE, 1, 1, 100), (BONE, 1, 2, 100)],
      quad(L=.8, H=.42, W=.38, leg=.25, legT=.09, coat=T("darkgrey"), head=(.32, .3, .3), headUp=-.05, snout=(.12, .14, .16, X("pig_snout")), ears=(.05, .08, .05, T("darkgrey")), mane=T("darkbrown"),
           tail=(.25, .03, .03, T("darkgrey"), .1), hoof=T("hoof"), extra=[("front", (.03, -.02, .1), (.04, .14, .03), T("ivory"), True)]),
      "grey hog, dark mane, curved tusks")
beast("badger", "badger", False, 18, N, "Forest", (1, 2), 0.45, 3.5, "Grunt", [(MEAT, 1, 1, 100), (LE, 1, 2, 100), (BONE, 1, 1, 40)],
      quad(L=.6, H=.26, W=.32, leg=.1, legT=.08, coat=T("grey"), legTex=T("black"), belly=T("black"), head=(.2, .16, .18), headTex=T("white"), snout=(.1, .08, .08, T("black")), ears=(.04, .04, .03, T("white")),
           tail=(.12, .07, .12, T("grey"), 0), extra=[("head", (.02, .03, .05), (.18, .07, .04), T("black"), True)]),
      "grey, black legs, striped white face")
beast("emu", "emu", False, 20, S, "Grass", (2, 4), 0.8, 6.5, "Bird", [(FE, 3, 5, 100), (MEAT, 1, 2, 100), (BONE, 1, 1, 30)],
      quad(L=.6, H=.5, W=.45, leg=.75, legT=.06, coat=T("shaggy"), legTex=T("darkgrey"), head=(.12, .11, .1), headTex=T("darkgrey"), neck=.1, neckUp=.45, snout=(.07, .04, .05, T("darkgrey")), biped=True,
           tail=(.15, .3, .35, T("shaggy"), -.1), hoof=T("darkgrey")),
      "shaggy brown bird on long grey legs")
beast("kangaroo", "kangaroo", False, 22, N, "Grass", (2, 5), 0.8, 6.0, "Small", [(MEAT, 2, 3, 100), (LE, 1, 2, 100)],
      quad(L=.5, H=.6, W=.35, leg=.45, legT=.12, coat=T("rust"), belly=T("cream"), head=(.22, .18, .16), neckUp=.25, snout=(.1, .09, .09, T("tan")), ears=(.05, .15, .04, T("rust")), biped=True,
           tail=(.6, .12, .12, T("rust"), -.4), hoof=T("rust"), extra=[("body", (.2, .1, .12), (.08, .25, .06), T("rust"), True)]),
      "upright red body, big feet, thick tail")
beast("ostrich", "ostrich", False, 24, N, "Hot", (2, 4), 0.9, 7.0, "Bird", [(FE, 4, 7, 100), (MEAT, 2, 3, 100), (BONE, 1, 1, 100)],
      quad(L=.75, H=.55, W=.55, leg=.95, legT=.07, coat=T("black"), legTex=T("pink"), head=(.12, .1, .09), headTex=T("pink"), neck=.15, neckUp=.75, snout=(.08, .04, .06, T("ivory")), biped=True,
           tail=(.15, .25, .4, T("white"), .05), hoof=T("pink"), extra=[("body", (.05, .05, .3), (.45, .3, .04), T("white"), True)]),
      "black plumes, white wings, tall pink neck and legs")
beast("mountaingoat", "mountain goat", False, 26, N, "Mountain", (2, 5), 0.6, 5.5, "Bleat", [(MEAT, 1, 2, 100), (WOOL, 1, 2, 100), (BONE, 1, 2, 100), (LE, 1, 1, 50)],
      quad(L=.85, H=.48, W=.38, leg=.45, legT=.09, coat=T("white"), head=(.26, .24, .2), neck=.08, neckUp=.15, snout=(.08, .12, .12, T("white")), ears=(.04, .06, .06, T("white")),
           tail=(.06, .08, .08, T("white"), .05), hoof=T("black"), extra=[("head", (-.05, .18, .06), (.04, .16, .04), T("black"), True), ("front", (-.02, -.18, 0), (.06, .12, .06), T("white"), False)]),
      "white goat, black dagger horns, beard")
beast("boar", "wild boar", False, 28, N, "Forest", (2, 4), 0.6, 5.2, "Grunt", [(MEAT, 2, 4, 100), (LE, 1, 2, 100), (BONE, 1, 1, 100)],
      quad(L=.95, H=.5, W=.42, leg=.3, legT=.1, coat=T("shaggy"), head=(.36, .34, .32), headUp=-.05, snout=(.14, .14, .16, X("pig_snout")), ears=(.06, .1, .05, T("darkbrown")), mane=T("darkbrown"),
           tail=(.2, .03, .03, T("darkbrown"), .05), hoof=T("hoof"), extra=[("front", (.04, -.03, .11), (.05, .12, .035), T("ivory"), True)]),
      "bristly brown hog, white tusks")
beast("baboon", "baboon", False, 30, A, "Hot", (3, 6), 0.7, 5.5, "Growl", [(MEAT, 1, 2, 100), (LE, 1, 1, 100), (BONE, 1, 1, 100)],
      quad(L=.6, H=.35, W=.3, leg=.32, legT=.08, coat=T("olive"), head=(.2, .2, .2), neckUp=.08, snout=(.14, .1, .1, T("pink")), mane=T("grey"), tail=(.35, .07, .07, T("olive"), .1),
           extra=[("body", (-.32, -.08, 0), (.08, .12, .2), T("red"), False)]),
      "olive monkey, grey mantle, long pink muzzle")
beast("ibex", "ibex", False, 32, N, "Mountain", (2, 4), 0.6, 5.5, "Bleat", [(MEAT, 2, 2, 100), (LE, 1, 1, 100), (BONE, 1, 2, 100)],
      quad(L=.9, H=.48, W=.38, leg=.48, legT=.09, coat=T("tan"), belly=T("cream"), head=(.26, .22, .2), neck=.1, neckUp=.15, snout=(.07, .12, .12, T("tan")), ears=(.04, .07, .05, T("tan")),
           tail=(.06, .08, .08, T("darkbrown"), .05), hoof=T("hoof"), extra=[("head", (-.02, .17, .07), (.06, .18, .05), T("bark"), True), ("head", (-.18, .28, .07), (.36, .06, .05), T("bark"), True)]),
      "tan goat, great swept-back ridged horns")
beast("hyena", "hyena", False, 35, A, "Hot", (3, 5), 0.8, 5.8, "Howl", [(MEAT, 1, 2, 100), (BONE, 2, 3, 100), (LE, 1, 1, 100)],
      quad(L=.8, H=.4, W=.3, leg=.45, legT=.09, coat=T("hyena"), head=(.26, .22, .2), neckUp=.05, snout=(.14, .11, .12, T("darkgrey")), ears=(.07, .08, .04, T("darkgrey")), mane=T("darkbrown"),
           tail=(.2, .07, .07, T("darkbrown"), -.05), extra=[("body", (.2, .1, 0), (.4, .15, .3), T("hyena"), False)]),
      "spotted, high shoulders, dark mane and muzzle")
beast("lynx", "lynx", False, 38, A, "Snow", (1, 1), 0.7, 5.9, "Growl", [(LE, 2, 2, 100), (MEAT, 1, 1, 100), (BONE, 1, 1, 100)],
      quad(L=.75, H=.36, W=.28, leg=.42, legT=.1, coat=T("cheetah"), head=(.22, .2, .2), snout=(.07, .08, .1, T("white")), ears=(.04, .13, .03, T("black")), tail=(.1, .08, .08, T("black"), .05),
           extra=[("head", (-.05, -.08, .1), (.06, .08, .04), T("white"), True)]),
      "pale spotted cat, tufted ears, bob tail, ruff")
beast("cassowary", "cassowary", False, 42, A, "Forest", (1, 2), 0.8, 6.0, "Bird", [(FE, 3, 6, 100), (MEAT, 2, 2, 100), (BONE, 1, 2, 100)],
      quad(L=.7, H=.6, W=.5, leg=.7, legT=.08, coat=T("black"), legTex=T("grey"), head=(.13, .12, .1), headTex=T("blue"), neck=.1, neckUp=.5, snout=(.08, .04, .05, T("darkgrey")), biped=True, hoof=T("grey"),
           extra=[("head", (-.01, .12, 0), (.1, .12, .04), T("bark"), False), ("front", (-.04, -.15, .03), (.03, .1, .03), T("red"), True)]),
      "black bird, blue neck, horn casque, red wattles")
beast("tuskscorp", "Tuskscorp", True, 46, A, "Hot", (1, 2), 0.6, 5.6, "Growl", [(MEAT, 2, 3, 100), (LE, 1, 2, 100), (BONE, 1, 2, 100), (TOPAZ, 1, 1, 18), (STEEL, 1, 1, 10)],
      quad(L=1.0, H=.5, W=.45, leg=.3, legT=.1, coat=T("shaggy"), head=(.36, .32, .32), headUp=-.05, snout=(.14, .14, .16, X("pig_snout")), eyes=BE, hoof=T("hoof"),
           extra=[("front", (.04, -.03, .11), (.05, .12, .035), T("ivory"), True), ("body", (-.6, .15, 0), (.3, .12, .12), T("chitin"), False), ("body", (-.75, .42, 0), (.12, .4, .12), T("chitin"), False),
                  ("body", (-.6, .68, 0), (.32, .11, .11), T("chitin"), False), ("body", (-.42, .62, 0), (.1, .16, .06), X("boss_quill"), False), ("front", (.25, -.2, .25), (.32, .1, .12), T("chitin"), True)]),
      "boar + scorpion tail and pincers")
beast("elk", "red stag", False, 45, N, "Forest", (2, 5), 0.8, 6.5, "Low", [(MEAT, 3, 4, 100), (LE, 1, 2, 100), (BONE, 1, 2, 100)],
      quad(L=1.25, H=.55, W=.42, leg=.75, legT=.1, coat=T("brown"), belly=T("tan"), head=(.34, .26, .22), neck=.2, neckUp=.35, mane=T("darkbrown"), snout=(.1, .14, .15, T("darkbrown")),
           ears=(.05, .12, .04, T("brown")), tail=(.06, .1, .1, T("cream"), .05), hoof=T("hoof"),
           extra=[("head", (-.05, .3, .12), (.04, .35, .04), T("ivory"), True), ("head", (-.08, .45, .22), (.04, .04, .24), T("ivory"), True), ("head", (.06, .42, .18), (.18, .04, .04), T("ivory"), True)]),
      "brown deer, dark neck mane, branching antlers")
beast("camel", "camel", False, 48, N, "Hot", (2, 4), 0.7, 5.0, "Low", [(MEAT, 3, 5, 100), (LE, 2, 2, 100), (WOOL, 1, 2, 100)],
      quad(L=1.3, H=.6, W=.5, leg=1.0, legT=.12, coat=T("sand"), head=(.36, .22, .2), neck=.4, neckUp=.4, snout=(.1, .14, .15, T("tan")), ears=(.04, .06, .04, T("sand")), tail=(.06, .35, .06, T("tan"), -.15),
           hoof=T("tan"), hump=(-.05, .35, .5, T("sand"))),
      "sandy, one big hump, long neck and legs")
beast("wolverine", "wolverine", False, 52, A, "Snow", (1, 1), 0.6, 5.6, "Growl", [(LE, 2, 3, 100), (MEAT, 1, 2, 100), (BONE, 1, 1, 100)],
      quad(L=.75, H=.38, W=.36, leg=.2, legT=.11, coat=T("darkbrown"), legTex=T("black"), head=(.24, .2, .22), snout=(.08, .1, .12, T("black")), ears=(.05, .05, .04, T("darkbrown")),
           tail=(.25, .12, .12, T("shaggy"), 0), extra=[("body", (-.05, .06, .19), (.6, .1, .02), T("tan"), True)]),
      "stocky dark brown, tan side stripes")
beast("yak", "yak", False, 55, N, "Mountain", (2, 5), 0.6, 5.0, "Low", [(MEAT, 3, 4, 100), (WOOL, 2, 4, 100), (LE, 1, 2, 100), (BONE, 1, 1, 100)],
      quad(L=1.4, H=.75, W=.65, leg=.6, legT=.15, coat=T("black"), head=(.38, .34, .32), headUp=-.05, snout=(.1, .18, .2, T("darkgrey")), hump=(.25, .2, .6, T("black")), tail=(.12, .45, .12, T("black"), -.2),
           hoof=T("hoof"), extra=[("body", (0, -.3, 0), (1.3, .3, .7), T("shaggy"), False), ("head", (-.05, .18, .2), (.06, .06, .2), T("ivory"), True), ("head", (-.05, .3, .31), (.05, .18, .05), T("ivory"), True)]),
      "black, shaggy skirt, white upturned horns")
beast("muskox", "musk ox", False, 58, N, "Snow", (3, 6), 0.55, 5.0, "Low", [(MEAT, 3, 4, 100), (WOOL, 2, 4, 100), (LE, 1, 2, 100), (BONE, 1, 2, 100)],
      quad(L=1.3, H=.8, W=.7, leg=.45, legT=.15, coat=T("shaggy"), head=(.36, .34, .32), headUp=-.1, snout=(.08, .16, .18, T("darkgrey")), hoof=T("hoof"),
           extra=[("body", (0, -.32, 0), (1.35, .35, .75), T("darkbrown"), False), ("head", (-.02, .17, 0), (.18, .07, .42), T("ivory"), False), ("head", (.04, .02, .22), (.08, .2, .06), T("ivory"), True)]),
      "long dark coat, boss of hooked horns")
beast("moose", "moose", False, 62, N, "Lowland", (1, 2), 0.7, 6.0, "Low", [(MEAT, 4, 6, 100), (LE, 2, 3, 100), (BONE, 2, 2, 100)],
      quad(L=1.6, H=.75, W=.55, leg=1.05, legT=.14, coat=T("darkbrown"), legTex=T("tan"), head=(.5, .3, .26), neck=.2, neckUp=.15, headUp=0, snout=(.14, .2, .22, T("darkbrown")),
           hump=(.4, .2, .6, T("darkbrown")), ears=(.06, .12, .05, T("darkbrown")), tail=(.06, .1, .1, T("darkbrown"), .05), hoof=T("hoof"),
           extra=[("head", (-.1, .2, .2), (.05, .12, .05), T("cream"), True), ("head", (-.1, .28, .42), (.35, .05, .4), T("cream"), True), ("front", (-.1, -.25, 0), (.06, .18, .06), T("darkbrown"), False)]),
      "tall dark moose, pale legs, palmate antlers, bell")
beast("bison", "bison", False, 66, N, "Grass", (4, 8), 0.65, 5.5, "Low", [(MEAT, 4, 6, 100), (LE, 2, 3, 100), (BONE, 2, 2, 100), (WOOL, 1, 2, 100)],
      quad(L=1.7, H=.8, W=.7, leg=.65, legT=.17, coat=T("darkbrown"), head=(.42, .4, .38), headUp=-.15, snout=(.1, .2, .22, T("black")), hump=(.35, .35, .8, T("shaggy")), mane=T("shaggy"),
           tail=(.1, .4, .1, T("darkbrown"), -.15), hoof=T("hoof"), extra=[("head", (-.05, .18, .24), (.06, .12, .06), T("black"), True), ("front", (-.05, -.3, 0), (.1, .2, .14), T("shaggy"), False)]),
      "humped shaggy front, short black horns, herds")
beast("hootmaw", "Hootmaw", True, 68, A, "Cave", (1, 2), 0.55, 5.6, "Growl", [(FE, 3, 5, 100), (LE, 2, 2, 100), (MEAT, 2, 3, 100), (BONE, 1, 2, 100), (AMETH, 1, 1, 20)],
      quad(L=1.3, H=.75, W=.7, leg=.45, legT=.2, coat=T("darkbrown"), belly=T("grey"), head=(.45, .45, .48), headTex=X("eagle_feather"), headUp=.05, snout=(.08, .1, .1, X("eagle_beak")), eyes=BE,
           ears=(.08, .14, .06, X("eagle_feather")), extra=[("front", (-.03, .07, .11), (.03, .14, .14), T("ivory"), True), ("body", (0, .36, 0), (1.0, .06, .2), T("white"), False),
                                                             ("body", (.1, 0, .36), (.6, .5, .04), X("eagle_feather"), True)]),
      "owl head and wings + bear body + badger stripe")
beast("leopard", "leopard", False, 70, A, "Forest", (1, 1), 0.7, 6.0, "Growl", [(LE, 2, 3, 100), (MEAT, 1, 2, 100), (BONE, 1, 1, 100), (TOPAZ, 1, 1, 10)],
      quad(L=1.0, H=.38, W=.3, leg=.42, legT=.1, coat=T("leopard"), belly=T("cream"), head=(.26, .22, .22), snout=(.08, .09, .11, T("cream")), ears=(.05, .06, .03, T("golden")), tail=(.8, .07, .07, T("leopard"), .05)),
      "golden with rosettes, long tail")
beast("cheetah", "cheetah", False, 74, A, "Grass", (1, 2), 0.8, 6.1, "Growl", [(LE, 2, 2, 100), (MEAT, 1, 2, 100), (BONE, 1, 1, 100)],
      quad(L=1.0, H=.34, W=.26, leg=.55, legT=.08, coat=T("cheetah"), belly=T("white"), head=(.22, .18, .18), snout=(.07, .08, .09, T("cream")), ears=(.04, .05, .03, T("cheetah")),
           tail=(.7, .06, .06, T("cheetah"), 0), extra=[("front", (-.02, -.02, .05), (.02, .1, .02), T("black"), True)]),
      "lean, small spots, tear marks, long legs")
beast("duskfang", "Duskfang", True, 75, A, "Cave", (2, 4), 0.8, 6.0, "Howl", [(LE, 2, 2, 100), (BONE, 2, 2, 100), (MEAT, 1, 2, 100), (OBSID, 1, 1, 12)],
      quad(L=.95, H=.38, W=.3, leg=.45, legT=.09, coat=T("darkgrey"), legTex=T("black"), head=(.26, .22, .2), snout=(.15, .1, .11, T("black")), eyes=BE, ears=(.04, .22, .1, X("boss_wing")),
           tail=(.4, .08, .08, T("darkgrey"), .05), extra=[("body", (0, .25, .38), (.6, .03, .55), X("boss_wing"), True)]),
      "wolf + bat wings and bat ears")
beast("jaguar", "jaguar", False, 80, A, "Lowland", (1, 1), 0.7, 6.0, "Growl", [(LE, 2, 3, 100), (MEAT, 2, 2, 100), (BONE, 1, 2, 100), (JADE, 1, 1, 12)],
      quad(L=1.15, H=.46, W=.38, leg=.4, legT=.13, coat=T("leopard"), legTex=T("golden"), belly=T("cream"), head=(.32, .27, .28), snout=(.09, .11, .14, T("cream")), ears=(.05, .06, .04, T("golden")),
           tail=(.6, .08, .08, T("leopard"), 0)),
      "heavy rosetted cat, broad head")
beast("coilhart", "Coilhart", True, 84, A, "Forest", (1, 1), 0.7, 6.0, "Growl", [(LE, 2, 3, 100), (MEAT, 2, 3, 100), (BONE, 2, 2, 100), (EMER, 1, 1, 15)],
      quad(L=.8, H=.5, W=.4, leg=.75, legT=.1, coat=T("brown"), belly=T("cream"), head=(.3, .24, .2), neck=.2, neckUp=.35, snout=(.1, .12, .13, T("darkbrown")), eyes=BE, hoof=T("hoof"),
           extra=[("head", (-.05, .3, .12), (.04, .35, .04), X("boss_antler"), True), ("head", (-.08, .45, .22), (.04, .04, .24), X("boss_antler"), True),
                  ("body", (-.75, -.35, 0), (.8, .3, .3), T("green"), False), ("body", (-1.4, -.55, .2), (.6, .22, .22), T("green"), False), ("body", (-1.85, -.62, .45), (.4, .15, .15), T("scales"), False)]),
      "stag front + green serpent hind body")
beast("gorilla", "gorilla", False, 86, N, "Forest", (3, 5), 0.5, 5.0, "Growl", [(MEAT, 2, 3, 100), (LE, 2, 2, 100), (BONE, 2, 3, 100)],
      quad(L=.8, H=.85, W=.7, leg=.4, legT=.2, coat=T("black"), head=(.32, .34, .32), neckUp=.1, snout=(.08, .16, .2, T("darkgrey")),
           extra=[("body", (.3, 0, .42), (.22, .9, .22), T("black"), True), ("body", (-.15, .25, 0), (.5, .3, .72), T("grey"), False)]),
      "black ape, long arms, silver back")
beast("brownbear", "brown bear", False, 92, A, "Forest", (1, 2), 0.6, 5.8, "Growl", [(MEAT, 3, 5, 100), (LE, 2, 3, 100), (BONE, 2, 3, 100)],
      quad(L=1.5, H=.8, W=.75, leg=.5, legT=.22, coat=T("brown"), head=(.42, .38, .4), headUp=-.05, snout=(.16, .16, .2, T("tan")), ears=(.08, .08, .05, T("brown")), hump=(.35, .15, .5, T("brown")),
           tail=(.08, .1, .1, T("brown"), 0), extra=[("front", (.15, -.12, 0), (.04, .06, .08), T("black"), False)]),
      "big brown bear, shoulder hump, tan muzzle")
beast("komodo", "komodo dragon", False, 98, A, "Hot", (1, 2), 0.45, 5.2, "Growl", [(LE, 2, 3, 100), (MEAT, 2, 3, 100), (BONE, 1, 2, 100), (EMER, 1, 1, 10)],
      quad(L=1.5, H=.3, W=.4, leg=.15, legT=.12, coat=T("scales"), belly=T("olive"), head=(.35, .16, .24), headUp=-.12, snout=(.12, .1, .16, T("scales")), tail=(1.2, .16, .18, T("scales"), -.1),
           extra=[("front", (.1, -.08, 0), (.08, .02, .03), T("pink"), False)]),
      "long low scaly lizard, forked tongue")
beast("pincerelk", "Pincerelk", True, 100, A, "Lowland", (1, 2), 0.7, 5.8, "Low", [(MEAT, 3, 4, 100), (LE, 2, 2, 100), (BONE, 2, 3, 100), (PEARL, 1, 2, 25), (SAPPH, 1, 1, 10)],
      quad(L=1.3, H=.6, W=.5, leg=.8, legT=.12, coat=T("rust"), legTex=T("red"), head=(.4, .28, .24), neck=.2, neckUp=.3, snout=(.12, .16, .18, T("darkbrown")), eyes=BE, hoof=T("red"),
           extra=[("body", (0, .3, 0), (1.2, .25, .65), T("red"), False), ("front", (.2, -.45, .3), (.4, .18, .16), T("red"), True), ("front", (.42, -.36, .3), (.14, .1, .14), T("chitin"), True),
                  ("head", (-.1, .25, .25), (.3, .05, .35), T("cream"), True)]),
      "elk + crab shell and great claws")
beast("lion", "lion", False, 105, A, "Grass", (2, 5), 0.7, 6.0, "Growl", [(LE, 2, 3, 100), (MEAT, 2, 4, 100), (BONE, 2, 2, 100), (SUN, 1, 1, 5)],
      quad(L=1.5, H=.55, W=.45, leg=.6, legT=.15, coat=T("golden"), belly=T("cream"), head=(.36, .32, .32), snout=(.1, .14, .17, T("cream")), ears=(.06, .07, .04, T("golden")), mane=T("rust"),
           tail=(.8, .07, .07, T("golden"), .05), extra=[("head", (-.08, 0, 0), (.24, .6, .62), T("rust"), False), ("body", (-1.55, .13, 0), (.12, .14, .14), T("rust"), False)]),
      "golden, russet mane, tufted tail, prides")
beast("tiger", "tiger", False, 112, A, "Forest", (1, 1), 0.7, 6.0, "Growl", [(LE, 3, 3, 100), (MEAT, 3, 4, 100), (BONE, 2, 2, 100), (RUBY, 1, 1, 8)],
      quad(L=1.7, H=.6, W=.5, leg=.58, legT=.16, coat=T("tiger"), belly=T("white"), head=(.38, .34, .34), snout=(.1, .14, .18, T("white")), ears=(.06, .07, .04, T("tiger")), tail=(.9, .08, .08, T("tiger"), 0),
           extra=[("head", (-.02, -.1, .18), (.2, .16, .04), T("white"), True)]),
      "orange with black stripes, white cheeks")
beast("ramlion", "Ramlion", True, 115, A, "Mountain", (1, 2), 0.7, 6.0, "Growl", [(LE, 3, 3, 100), (MEAT, 3, 3, 100), (BONE, 2, 3, 100), (WOOL, 1, 3, 100), (RUBY, 1, 1, 12), (SILVER, 1, 1, 8)],
      quad(L=1.5, H=.55, W=.46, leg=.6, legT=.15, coat=T("golden"), belly=T("cream"), head=(.34, .3, .28), headTex=T("white"), snout=(.1, .16, .18, T("white")), eyes=BE, mane=X("sheep_wool"),
           tail=(.8, .07, .07, T("golden"), .05), extra=[("head", (-.1, .18, .18), (.18, .18, .08), X("cow_horn"), True), ("head", (0, 0, .25), (.12, .2, .06), X("cow_horn"), True),
                                                          ("front", (-.04, -.24, 0), (.06, .14, .06), T("white"), False)]),
      "lion body + ram head, curled horns, fleece mane")
beast("polarbear", "polar bear", False, 120, A, "Snow", (1, 1), 0.6, 5.8, "Growl", [(MEAT, 4, 6, 100), (LE, 3, 3, 100), (BONE, 2, 3, 100), (SAPPH, 1, 1, 10)],
      quad(L=1.9, H=.9, W=.85, leg=.6, legT=.25, coat=T("ivory"), head=(.44, .36, .38), neck=.25, headUp=-.05, snout=(.18, .16, .2, T("ivory")), ears=(.07, .07, .05, T("ivory")),
           tail=(.1, .1, .1, T("ivory"), 0), extra=[("front", (.17, -.1, 0), (.04, .06, .08), T("black"), False)]),
      "huge cream-white bear, long neck")
beast("hippo", "hippopotamus", False, 128, A, "Lowland", (2, 4), 0.5, 5.5, "Low", [(MEAT, 5, 7, 100), (LE, 3, 4, 100), (BONE, 2, 3, 100), (AMETH, 1, 1, 8)],
      quad(L=2.2, H=1.0, W=1.1, leg=.4, legT=.3, coat=T("hippo"), belly=T("pink"), head=(.6, .55, .7), headUp=-.25, snout=(.25, .4, .8, T("hippo")), ears=(.07, .08, .05, T("hippo")),
           tail=(.15, .12, .12, T("hippo"), 0), extra=[("front", (.2, -.2, .25), (.06, .12, .06), T("ivory"), True), ("head", (.18, .27, .22), (.08, .08, .08), T("pink"), True)]),
      "barrel body, huge square muzzle, tusks")
beast("mandrillisk", "Mandrillisk", True, 130, A, "Hot", (2, 3), 0.6, 5.8, "Growl", [(LE, 3, 3, 100), (MEAT, 2, 3, 100), (BONE, 2, 2, 100), (JADE, 1, 2, 15)],
      quad(L=1.4, H=.4, W=.5, leg=.25, legT=.14, coat=T("scales"), belly=T("olive"), head=(.3, .3, .3), headTex=T("olive"), snout=(.16, .14, .14, T("red")), eyes=BE, mane=T("blue"),
           tail=(1.1, .16, .18, T("scales"), -.1), extra=[("front", (.02, -.02, .08), (.1, .06, .03), T("blue"), True), ("body", (-.1, .3, 0), (1.0, .2, .05), T("teal"), False)]),
      "mandrill face + lizard body and back sail")
beast("rhino", "rhinoceros", False, 136, N, "Hot", (1, 2), 0.55, 5.8, "Low", [(MEAT, 5, 7, 100), (LE, 3, 5, 100), (BONE, 2, 3, 100), (OBSID, 1, 1, 10)],
      quad(L=2.2, H=.95, W=.9, leg=.6, legT=.28, coat=T("bark"), head=(.6, .45, .45), headUp=-.25, snout=(.2, .3, .36, T("bark")), ears=(.07, .14, .05, T("bark")), tail=(.1, .25, .06, T("bark"), -.1),
           hoof=T("darkgrey"), extra=[("front", (.15, .2, 0), (.1, .36, .1), T("ivory"), False), ("front", (-.12, .2, 0), (.08, .18, .08), T("ivory"), False)]),
      "grey armoured hide, two horns")
beast("elephant", "elephant", False, 145, N, "Grass", (3, 6), 0.6, 5.5, "Low", [(MEAT, 6, 9, 100), (LE, 3, 5, 100), (BONE, 3, 5, 100), (DIAM, 1, 1, 5)],
      quad(L=2.6, H=1.4, W=1.3, leg=1.3, legT=.4, coat=T("grey"), head=(.8, .8, .8), headUp=-.1, tail=(.1, .6, .06, T("grey"), -.3), hoof=T("bark"),
           extra=[("head", (-.1, 0, .55), (.08, .8, .6), T("grey"), True), ("front", (.12, -.5, 0), (.22, .9, .22), T("grey"), False), ("front", (.15, -.42, .22), (.4, .08, .08), T("ivory"), True)]),
      "grey giant, fan ears, trunk, ivory tusks")
beast("shellhorn", "Shellhorn", True, 150, N, "Hot", (1, 1), 0.4, 4.5, "Low", [(LE, 3, 5, 100), (MEAT, 4, 6, 100), (BONE, 3, 4, 100), (DIAM, 1, 1, 8), (TUNG, 1, 1, 6)],
      quad(L=2.0, H=.7, W=1.1, leg=.45, legT=.3, coat=T("bark"), head=(.55, .4, .42), headUp=-.25, snout=(.2, .28, .34, T("bark")), eyes=BE, hoof=T("darkgrey"), tail=(.2, .15, .15, T("bark"), -.1),
           extra=[("body", (0, .45, 0), (2.1, .5, 1.25), T("moss"), False), ("body", (0, .75, 0), (1.4, .25, .9), X("boss_scales"), False), ("front", (.15, .2, 0), (.1, .4, .1), T("ivory"), False)]),
      "rhino + mossy tortoise shell")
beast("ursarach", "Ursarach", True, 170, A, "Cave", (1, 1), 0.6, 6.0, "Growl", [(LE, 3, 4, 100), (MEAT, 3, 5, 100), (BONE, 3, 3, 100), (AMETH, 1, 2, 15), (MITHRIL, 1, 1, 8)],
      quad(L=1.6, H=.8, W=.8, leg=.55, legT=.22, coat=T("black"), head=(.44, .38, .4), snout=(.14, .15, .2, T("darkgrey")), eyes=BE, ears=(.07, .07, .05, T("black")),
           extra=[("front", (-.01, .12, .06), (.03, .05, .05), BE, True), ("body", (.3, .1, .75), (.12, .12, .7), T("chitin"), True), ("body", (-.1, .1, .75), (.12, .12, .7), T("chitin"), True),
                  ("body", (.3, -.3, 1.05), (.1, .7, .1), T("chitin"), True), ("body", (-.1, -.3, 1.05), (.1, .7, .1), T("chitin"), True)]),
      "black bear + four spider legs, many eyes")
beast("beakhart", "Beakhart", True, 190, A, "Mountain", (1, 1), 0.8, 6.1, "Growl", [(FE, 5, 8, 100), (LE, 3, 3, 100), (MEAT, 3, 4, 100), (BONE, 2, 3, 100), (SUN, 1, 1, 10), (MITHRIL, 1, 1, 10)],
      quad(L=1.3, H=.6, W=.48, leg=.85, legT=.11, coat=T("brown"), belly=T("cream"), head=(.32, .3, .28), headTex=X("eagle_white"), neck=.2, neckUp=.4, snout=(.14, .1, .12, X("eagle_beak")), eyes=BE, hoof=T("hoof"),
           extra=[("head", (-.05, .3, .12), (.04, .4, .04), X("boss_antler"), True), ("head", (-.05, .5, .24), (.04, .04, .26), X("boss_antler"), True), ("body", (0, .2, .3), (.9, .4, .05), X("eagle_feather"), True)]),
      "stag + eagle head and folded wings")
beast("frostmaw", "Frostmaw", True, 210, A, "Snow", (1, 1), 0.6, 6.0, "Growl", [(LE, 4, 5, 100), (MEAT, 5, 7, 100), (BONE, 3, 4, 100), (SAPPH, 1, 2, 20), (DIAM, 1, 1, 8)],
      quad(L=2.0, H=.95, W=.9, leg=.6, legT=.26, coat=T("frost"), head=(.48, .4, .42), neck=.2, headUp=-.05, snout=(.18, .18, .24, T("white")), eyes=BE, ears=(.07, .07, .05, T("frost")),
           extra=[("front", (.12, -.38, .08), (.05, .4, .05), T("ivory"), True), ("head", (-.1, .22, .24), (.22, .2, .1), X("cow_horn"), True), ("body", (0, .55, 0), (1.4, .18, .5), T("blue"), False)]),
      "polar bear + walrus tusks + ram horns, ice ridge")
beast("hydrabison", "Hydrabison", True, 230, A, "Grass", (1, 1), 0.6, 6.0, "Growl", [(MEAT, 5, 8, 100), (LE, 4, 5, 100), (BONE, 3, 5, 100), (EMER, 1, 2, 20), (ASTRAL, 1, 1, 5)],
      quad(L=1.8, H=.85, W=.75, leg=.65, legT=.18, coat=T("darkbrown"), head=(.42, .4, .38), headUp=-.15, snout=(.1, .2, .22, T("black")), eyes=BE, hump=(.35, .35, .8, T("shaggy")), hoof=T("hoof"),
           tail=(.1, .4, .1, T("darkbrown"), -.15), extra=[("body", (.5, .6, .35), (.15, .6, .15), T("green"), True), ("body", (.6, .95, .4), (.3, .18, .2), T("scales"), True),
                                                           ("body", (.75, .95, .47), (.03, .04, .04), BE, True), ("head", (-.05, .18, .24), (.06, .14, .06), T("black"), True)]),
      "bison + two serpent necks and heads")
beast("mammothrax", "Mammothrax", True, 260, A, "Hot", (1, 1), 0.55, 5.8, "Low", [(MEAT, 7, 10, 100), (LE, 4, 6, 100), (BONE, 4, 6, 100), (RUBY, 1, 2, 25), (DIAM, 1, 1, 12), (ASTRAL, 1, 1, 10)],
      quad(L=2.8, H=1.4, W=1.3, leg=1.2, legT=.42, coat=T("shaggy"), head=(.8, .8, .8), headUp=-.1, eyes=BE, snout=(.5, .25, .4, T("scales")), hoof=T("bark"),
           extra=[("head", (-.1, 0, .55), (.08, .8, .6), T("shaggy"), True), ("front", (.3, -.4, .22), (.6, .08, .08), T("ivory"), True), ("body", (-1.6, .3, 0), (.5, .25, .25), T("chitin"), False),
                  ("body", (-1.85, .85, 0), (.25, .9, .25), T("chitin"), False), ("body", (-1.5, 1.35, 0), (.6, .22, .22), T("chitin"), False), ("body", (-1.15, 1.2, 0), (.15, .3, .1), X("boss_quill"), False)]),
      "mammoth + crocodile jaws + scorpion tail")
beast("behemoroth", "Behemoroth", True, 300, A, "Lowland", (1, 1), 0.5, 6.0, "Growl", [(MEAT, 8, 12, 100), (LE, 5, 7, 100), (BONE, 5, 7, 100), (SUN, 1, 2, 30), (DIAM, 1, 2, 20), (ASTRAL, 1, 2, 15)],
      quad(L=2.6, H=1.2, W=1.3, leg=.5, legT=.36, coat=T("ember"), belly=T("hippo"), head=(.7, .62, .8), headUp=-.25, snout=(.3, .45, .9, T("hippo")), eyes=BE, mane=X("boss_mane"),
           tail=(1.8, .3, .35, X("croc_skin"), -.2), extra=[("head", (-.1, 0, 0), (.4, 1.0, 1.2), X("boss_mane"), False), ("front", (.25, .3, 0), (.14, .5, .14), T("ivory"), False),
                                                           ("front", (.25, -.25, .3), (.08, .16, .08), T("ivory"), True)]),
      "hippo + rhino horn + lion mane + crocodile tail, ember hide")
B.sort(key=lambda b: b["level"])
FIRST = len(B)
# --- the ones added after the first, in the order they were added (levels 1 to 600) ---
import beasts_more  # noqa: E402  (appends to B)
beasts_more.add(beast, quad, T, X, BE, S, N, A, MEAT, FE, CH, LE, BONE, WOOL)

# Home biomes (Terrain::Biome): a beast's hotspots and spawns are only where the biome that weighs most is one of these.
BIOME_BITS = dict(Temperate=0, Savanna=1, Swamp=2, Badlands=3, Autumn=4, Tundra=5, Jungle=6, Meadow=7, Ash=8, Desert=9, Arctic=10)
LAND_BIOMES = dict(Grass=("Temperate", "Meadow"), Forest=("Temperate", "Autumn"), Snow=("Arctic", "Tundra"), Hot=("Savanna", "Badlands", "Desert"),
                   Desert=("Desert",), Lowland=("Swamp", "Temperate"), Mountain=("Temperate", "Tundra", "Badlands"), Cave=tuple(BIOME_BITS),
                   Dungeon=tuple(BIOME_BITS), Any=tuple(BIOME_BITS))
BEAST_BIOMES = {
    # the savanna and the badlands
    "emu": ("Savanna", "Meadow"), "kangaroo": ("Savanna", "Meadow"), "cheetah": ("Savanna",), "lion": ("Savanna",), "elephant": ("Savanna",),
    "zebra": ("Savanna",), "giraffe": ("Savanna",), "warthog": ("Savanna", "Badlands"), "hyena": ("Savanna", "Badlands"), "baboon": ("Savanna", "Badlands"),
    "ostrich": ("Savanna", "Desert"), "camel": ("Desert", "Badlands"), "oryx": ("Desert", "Savanna"), "Dunestrider": ("Desert",), "meerkat": ("Desert", "Savanna"),
    "armadillo": ("Savanna", "Badlands"), "jackal": ("Savanna", "Desert", "Badlands"), "rhinoceros": ("Savanna",), "giant tortoise": ("Savanna", "Swamp"),
    "Tuskscorp": ("Badlands", "Desert"), "Shellhorn": ("Badlands",), "Mammothrax": ("Badlands", "Savanna"), "Armadhorn": ("Badlands",), "Hyenadon": ("Savanna", "Badlands"),
    "coyote": ("Meadow", "Savanna", "Badlands"), "Thundertusk": ("Savanna", "Meadow"), "Hydrabison": ("Meadow", "Savanna"),
    # the jungle
    "peacock": ("Jungle", "Meadow"), "cassowary": ("Jungle",), "leopard": ("Jungle", "Savanna"), "jaguar": ("Jungle", "Swamp"), "gorilla": ("Jungle",),
    "tiger": ("Jungle", "Autumn"), "Coilhart": ("Jungle",), "giant anteater": ("Jungle", "Savanna"), "gaur": ("Jungle",), "sloth bear": ("Jungle",),
    "Scalegrip": ("Jungle",), "Tigrizzly": ("Jungle", "Autumn"), "megatherium": ("Jungle",), "capybara": ("Swamp", "Jungle"), "Tuskapir": ("Jungle", "Swamp"),
    "Plumecat": ("Jungle", "Meadow"), "komodo dragon": ("Jungle", "Badlands"), "Mandrillisk": ("Jungle",),
    # the swamp
    "moose": ("Swamp", "Tundra", "Temperate"), "hippopotamus": ("Swamp", "Savanna"), "water buffalo": ("Swamp", "Savanna"), "Pincerelk": ("Swamp",),
    "Behemoroth": ("Swamp",), "Basiliskunk": ("Swamp",), "Antlerwyrm": ("Swamp",), "Hornasp": ("Swamp",), "Mirejaw": ("Swamp",),
    # the ash fields
    "Worldspine": ("Ash",), "Cragtitan": ("Ash", "Badlands"), "Sunmane": ("Ash", "Desert"), "Wyrmibex": ("Ash", "Tundra"), "Gorgox": ("Ash", "Badlands"),
    # meadows and the steppe
    "rabbit": ("Temperate", "Meadow", "Autumn"), "tarpan": ("Meadow", "Tundra"), "bison": ("Meadow", "Tundra", "Temperate"), "aurochs": ("Meadow", "Temperate"),
    "Gorehare": ("Meadow", "Temperate"), "smilodon": ("Tundra", "Meadow"), "yak": ("Tundra",), "lynx": ("Arctic", "Tundra", "Autumn"),
}
def biomes(b):
    names = BEAST_BIOMES.get(b["name"], LAND_BIOMES[b["land"]])
    return sum(1 << BIOME_BITS[n] for n in set(names))

def stats(b):
    parts, look, radius, height = b["model"]
    lvl, chim = b["level"], b["chim"]
    # (Past 300 it grows slower: a level 600 beast stays under the boss, Krikkenkakkelkookel at 1000.)
    health = (0.3 + 0.07 * min(lvl, 300) + 0.015 * max(lvl - 300, 0)) * (1.3 if chim else 1.0)
    damage = 0.10 + 0.08 * min(1.0, lvl / 60.0) + (0.06 if chim else 0.0) + (0.02 if b["temper"] == A else 0.0)
    sense = min(22.0, 9.0 + lvl / 25.0 + (4.0 if chim else 0.0))
    reach = 1.1 + radius * 0.8
    pause = 1.2 + radius * 0.35
    hi = b["herd"][1]
    thr = (0.55 if lvl < 30 else 0.6 if lvl < 100 else 0.66 if lvl < 200 else 0.72 if lvl <= 300 else 0.74) + (0.04 if chim else 0.0)
    if b["land"] == "Any":
        # The wanderers' hotspots are wide (most of the land has some of them): they are the fights of levels 5 to 50
        # everywhere, whatever beasts of its own a biome has.
        thr = 0.64
    cell = 380.0 if hi > 2 else 450.0
    return dict(health=round(health, 2), damage=round(damage, 3), sense=round(sense, 1), reach=round(reach, 2), pause=round(pause, 2), thr=round(thr, 2), cell=cell, wanted=max(1, hi), radius=radius, height=height)

# The drops: what the animal is made of (its meat, its hide, feathers or wool, its bones; each used by a recipe: cooking,
# bows and beds, arrows, the poultice, the bones traded at the towns), then by its level things of the existing crafts:
# an uncut gem (the chisel's), bars (the smithing's), a potion, and for a chimera arrows and now and then a weapon of the
# metal of its level. From level 300 a beast seldom drops the wyrmbone bow (Terrain::FirstBossBowLoot), more often the
# higher it is.
BASE = (MEAT, CH, FE, LE, WOOL, BONE)
HEALING, GREATER_HEALING, SUPER_HEALING, ARROWS, WYRMBONE_BOW = 152, 172, 186, 43, 285
def loot(b):
    lvl, chim = b["level"], b["chim"]
    base = [d for d in b["drops"] if d[0] in BASE]
    base = [d for d in base if d[0] in (MEAT, CH)][:1] + [d for d in base if d[0] in (LE, FE, WOOL)][:1] + [d for d in base if d[0] == BONE][:1]
    extra = []
    if lvl >= 300:
        extra.append((WYRMBONE_BOW, 1, 1, 1 + (lvl - 300) // 100 + (1 if chim else 0)))
    if chim and lvl >= 150:
        metal = 4 if lvl < 250 else 6 if lvl < 350 else 7 if lvl < 480 else 8
        kind = sum(map(ord, b["key"])) % 4
        weapon = (73 + metal - 3, 201 + metal, 211 + metal, 221 + metal)[kind]
        extra.append((weapon, 1, 1, 5))
    gem = min(9, lvl // 55)
    if lvl >= (12 if chim else 40):
        extra.append((103 + gem, 1, 1 + lvl // 300, min(30, 6 + lvl // 20)))
    if lvl >= (60 if chim else 200):
        bar = 0 if lvl < 100 else 1 if lvl < 170 else 2 if lvl < 240 else 3 if lvl < 330 else 4 if lvl < 460 else 5
        extra.append((67 + bar, 1, 1 + lvl // 150, min(35, 12 + lvl // 25)))
    if chim and lvl >= 120:
        extra.append((HEALING if lvl < 250 else GREATER_HEALING if lvl < 420 else SUPER_HEALING, 1, 1 + lvl // 300, 10))
    if lvl >= 250:
        extra.append((103 + min(9, gem + 1), 1, 1, 8))
    if chim and lvl >= 40:
        extra.append((ARROWS, 4, min(250, 8 + lvl // 30), 20))
    return (base + extra)[:6]

def f(v):
    s = ("%.3f" % v).rstrip("0")
    if s.endswith("."): s += "0"
    return s + "f"

HEADER = '''#pragma once

#include <cstdint>

namespace Tomulo {
    // The beasts of the land: real animals of every size (a rabbit to an elephant) and chimeras (beasts fused of the parts of
    // several animals), for every level from 1 to 600. Each kind is a Net::Species from FirstSpecies on, in the order of List
    // (only ever appended: the numbers go over the network). They live on the server in Game/chickens.cpp as the other
    // animals do, each kind in hotspots of its own (a noise of the world's seed, on its kind of land), in herds and packs,
    // farther out of spawn the higher their level; the client draws them from Client/beastlooks.inl.
    // Their health and their blows grow by their level as the other animals' do (Net::maxHealth, Skills::monsterDamageFactor),
    // and so does the xp of a hit on one (Server::strikeAnimal).
    namespace Beasts {
        // How it takes a player: it runs from a blow, fights whoever hits it (its herd with it), or also goes for a player
        // that comes near.
        namespace Temper {
            constexpr uint8_t Skittish = 0;
            constexpr uint8_t Neutral = 1;
            constexpr uint8_t Aggressive = 2;
        }
        // Where its hotspots are (Flock::beastGround): open grassland, the forest hotspots, the heights (30 m up), the snow,
        // hot dry open ground, the lowland basins by the water, the dark of the caves, the desert of the far south
        // (Terrain::BiomeDesert, the southernmost tenth of the world), or any dry land of any biome (the wanderers).
        namespace Land {
            constexpr uint8_t Grass = 0;
            constexpr uint8_t Forest = 1;
            constexpr uint8_t Mountain = 2;
            constexpr uint8_t Snow = 3;
            constexpr uint8_t Hot = 4;
            constexpr uint8_t Lowland = 5;
            constexpr uint8_t Cave = 6;
            constexpr uint8_t Desert = 7;
            // Only in the dungeons' raids (Game/boss.cpp, Flock::spawnRaid): never out in the land.
            constexpr uint8_t Dungeon = 8;
            constexpr uint8_t Any = 9;
        }
        // Its voice (the client's sounds): a bird's, a bleat, a grunt, a low moo and bellow, a growl and roar, a neigh,
        // a howl, a small one's squeak.
        namespace Voice {
            constexpr uint8_t Bird = 0;
            constexpr uint8_t Bleat = 1;
            constexpr uint8_t Grunt = 2;
            constexpr uint8_t Low = 3;
            constexpr uint8_t Growl = 4;
            constexpr uint8_t Neigh = 5;
            constexpr uint8_t Howl = 6;
            constexpr uint8_t Small = 7;
        }
        // A drop: low to high pieces of a loot kind (Terrain::lootName), with this chance in a hundred.
        struct Drop {
            int16_t loot;
            uint8_t low;
            uint8_t high;
            uint8_t percent;
        };
        struct Beast {
            const char* name;
            bool chimera;
            int level;
            // Health and the blow's damage before the level's scaling (as Net::baseHealth and the Fighting damage).
            float health;
            float damage;
            // Its body (Chickens::bodyRadius, bodyHeight), its walk and its run (a charge is kept under a sprinting player's).
            float radius;
            float height;
            float walk;
            float run;
            uint8_t temper;
            // How near an aggressive one goes for a player, how close it strikes, and the pause between its blows.
            float sense;
            float reach;
            float pause;
            // How many come together, where, the hotspot noise's cell (meters) and threshold, and how many may be near a
            // player in the middle of a hotspot.
            uint8_t herdLow;
            uint8_t herdHigh;
            uint8_t land;
            float cell;
            float threshold;
            uint8_t wanted;
            uint8_t voice;
            Drop drops[6];
            // Its home biomes: bit Terrain::Biome of each (Flock::beastGround spawns it only where the biome there is one).
            uint16_t biomes;
        };
        constexpr uint8_t FirstSpecies = 21;
        // (The last, empty one only ends the list.)
        inline constexpr Beast List[] = {
'''
FOOTER = '''            {}
        };
        constexpr int Count = static_cast<int>(sizeof(List) / sizeof(List[0])) - 1;
        inline const Beast* of(uint8_t species) {
            return species >= FirstSpecies && species < FirstSpecies + Count ? &List[species - FirstSpecies] : nullptr;
        }
        // The species of the beast of this name (as in List), worked out at compile time: a name not in List does not compile.
        constexpr bool sameName(const char* a, const char* b) {
            while (*a && *a == *b) {
                ++a;
                ++b;
            }
            return *a == *b;
        }
        constexpr uint8_t speciesNamed(const char* name) {
            for (int i = 0; i < Count; i++) {
                if (sameName(List[i].name, name)) return static_cast<uint8_t>(FirstSpecies + i);
            }
            throw "no beast of that name";
        }
        // How far out of spawn (meters) a beast of this level lives: the low ones anywhere, a level 300 one 7 km out, a level 600 one 14 km.
        inline float nearestFromSpawn(int level) {
            return level <= 8 ? 0.0f : static_cast<float>(level - 8) * 24.0f;
        }
    }
}
'''

def write(root, n):
    rows, looks, partsOut = [], [], []
    for b in B[:n]:
        s = stats(b)
        drops = ", ".join("{%d, %d, %d, %d}" % d for d in loot(b))
        rows.append('            // %s (%s)\n            {"%s", %s, %d, %s, %s, %s, %s, %s, %s, Temper::%s, %s, %s, %s, %d, %d, Land::%s, %s, %s, %d, Voice::%s, {%s}, 0x%03x},\n' % (
            b["about"], "chimera" if b["chim"] else "animal", b["name"], "true" if b["chim"] else "false", b["level"], f(s["health"]), f(s["damage"]), f(s["radius"]), f(s["height"]),
            f(b["walk"]), f(b["run"]), b["temper"], f(s["sense"]), f(s["reach"]), f(s["pause"]), b["herd"][0], b["herd"][1], b["land"], f(s["cell"]), f(s["thr"]), s["wanted"], b["voice"], drops, biomes(b)))
        parts, look, _, _ = b["model"]
        lines = []
        for off, size, tex, head, leg in parts:
            lines.append('            {{%s, %s, %s}, {%s, %s, %s}, "%s", %s, %d},' % (f(off[0]), f(off[1]), f(off[2]), f(size[0]), f(size[1]), f(size[2]), tex, "true" if head else "false", leg))
        partsOut.append("        // The %s: %s.\n        const Part BeastParts_%s[] = {\n%s\n        };\n" % (b["name"], b["about"], b["key"], "\n".join(lines)))
        looks.append("            {BeastParts_%s, sizeof(BeastParts_%s) / sizeof(BeastParts_%s[0]), %s, %s, %s, %s, %s, %s, %s, %s, %s}," % (
            b["key"], b["key"], b["key"], f(look["pivot"]), f(look["half"]), f(look["peckDrop"]), f(look["peckForward"]), f(look["swing"]), f(look["step"]), f(b["walk"] * 0.6), f(look["aimHeight"]), f(look["aimRadius"])))
    open(root + "/src/Game/beasts.hpp", "w", newline="\n").write(HEADER + "".join(rows) + FOOTER)
    inl = ("// The beasts' looks (Game/beasts.hpp), included by chickenview.cpp inside its unnamed namespace: the boxes of each standing\n"
           "// facing +X (as the other animals' Parts), and its SpeciesLook, in the order of Beasts::List. (The last, empty one ends the list.)\n"
           + "".join(partsOut) + "        const SpeciesLook BeastLooks[] = {\n" + "".join(l + "\n" for l in looks)
           + "            {nullptr, 0, 0.5f, 0.2f, 0.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f}\n        };\n"
           + "        static_assert(sizeof(BeastLooks) / sizeof(BeastLooks[0]) == static_cast<size_t>(Tomulo::Beasts::Count) + 1, \"a look for every beast\");\n")
    open(root + "/src/Client/beastlooks.inl", "w", newline="\n").write(inl)

if __name__ == "__main__":
    root, n = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else len(B)
    if n < 0:
        for b in B:
            s = stats(b)
            print(json.dumps(dict(biomes=[k for k, v in BIOME_BITS.items() if biomes(b) >> v & 1], name=b["name"], chim=b["chim"], level=b["level"], temper=b["temper"], land=b["land"], herd=b["herd"], drops=[(LOOT.get(d[0], d[0]), d[1], d[2], d[3]) for d in loot(b)], health=s["health"], radius=s["radius"])))
    else:
        write(root, n)
        print(len(B))
