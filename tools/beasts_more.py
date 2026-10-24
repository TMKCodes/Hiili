# The beasts added after the first 56 (tools/generate_beasts.py), in the order they were added: levels 1 to 600, about
# every 12 levels. Their drops here are what they first had; the loot rules (generate_beasts.py's tiered drops) fill them in.
def add(beast, quad, T, X, BE, S, N, A, MEAT, FE, CH, LE, BONE, WOOL):
    def basic(level, hide=LE, bones=True, extra=()):
        n = 1 + level // 100
        d = [(MEAT, n, n + 1, 100), (hide, max(1, n - 1), n, 100)]
        if bones:
            d.append((BONE, 1, 1 + level // 150, 100))
        return d + list(extra)
    G = BE
    beast("hedgehog", "hedgehog", False, 1, S, "Forest", (1, 2), 0.35, 2.5, "Small", basic(1),
          quad(L=.24, H=.15, W=.18, leg=.04, legT=.04, coat=T("quill"), belly=T("tan"), head=(.1, .09, .09), headTex=T("tan"), snout=(.05, .04, .04, T("darkbrown")), ears=(.02, .03, .02, T("tan")), eyes=X("chicken_eye"),
               extra=[("body", (-.02, .06, 0), (.26, .1, .2), T("quill"), False)]),
          "small, banded spines, pale face")
    beast("meerkat", "meerkat", False, 13, S, "Hot", (3, 6), 0.5, 5.0, "Small", basic(13),
          quad(L=.22, H=.3, W=.14, leg=.12, legT=.05, coat=T("sand"), belly=T("cream"), head=(.1, .1, .09), neckUp=.12, snout=(.05, .04, .05, T("darkbrown")), ears=(.02, .03, .02, T("darkbrown")), biped=True,
               tail=(.18, .04, .04, T("tan"), -.1), eyes=X("chicken_eye"), extra=[("head", (.03, .02, .04), (.04, .03, .02), T("darkbrown"), True)]),
          "upright sandy lookout, dark eye patches")
    beast("raccoon", "raccoon", False, 25, S, "Forest", (1, 3), 0.5, 4.8, "Small", basic(25),
          quad(L=.5, H=.26, W=.24, leg=.15, legT=.06, coat=T("grey"), legTex=T("black"), head=(.17, .14, .16), snout=(.07, .05, .06, T("white")), ears=(.04, .05, .02, T("grey")),
               tail=(.3, .1, .1, T("darkgrey"), .02), extra=[("head", (.04, .02, .05), (.12, .05, .04), T("black"), True), ("body", (-.45, .1, 0), (.06, .11, .11), T("white"), False), ("body", (-.6, .1, 0), (.06, .11, .11), T("white"), False)]),
          "grey, black mask, ringed tail")
    beast("capybara", "capybara", False, 38, S, "Lowland", (3, 6), 0.45, 4.6, "Small", basic(38),
          quad(L=.8, H=.45, W=.42, leg=.18, legT=.09, coat=T("rust"), head=(.3, .24, .22), headUp=-.05, snout=(.08, .16, .18, T("darkbrown")), ears=(.03, .04, .03, T("rust")), hoof=T("darkbrown")),
          "barrel-shaped russet rodent, blunt square head")
    beast("reindeer", "reindeer", False, 50, S, "Snow", (3, 6), 0.7, 6.0, "Bleat", basic(50, WOOL),
          quad(L=1.1, H=.5, W=.4, leg=.6, legT=.1, coat=T("grey"), belly=T("white"), head=(.3, .22, .2), neck=.15, neckUp=.25, mane=T("white"), snout=(.08, .12, .13, T("darkgrey")), ears=(.04, .08, .03, T("grey")), hoof=T("hoof"),
               tail=(.05, .08, .08, T("white"), .05), extra=[("head", (-.05, .25, .1), (.04, .3, .04), T("ivory"), True), ("head", (-.1, .38, .2), (.25, .04, .04), T("ivory"), True), ("head", (.06, .3, .05), (.12, .12, .03), T("ivory"), True)]),
          "grey-brown deer, white ruff, sweeping antlers")
    beast("alpaca", "alpaca", False, 62, S, "Mountain", (3, 5), 0.6, 5.5, "Bleat", basic(62, WOOL),
          quad(L=.85, H=.5, W=.42, leg=.55, legT=.1, coat=T("cream"), head=(.22, .2, .17), neck=.1, neckUp=.55, snout=(.08, .09, .1, T("tan")), ears=(.03, .1, .03, T("cream")), hoof=T("hoof"),
               tail=(.08, .12, .1, T("cream"), .1), extra=[("body", (0, .05, 0), (.9, .55, .46), T("cream"), False)]),
          "fluffy cream llama, long upright neck")
    beast("zebra", "zebra", False, 74, S, "Grass", (4, 7), 0.9, 6.1, "Neigh", basic(74),
          quad(L=1.25, H=.55, W=.42, leg=.72, legT=.11, coat=T("zebra"), head=(.42, .24, .22), neck=.3, neckUp=.35, headUp=.05, headTex=T("zebra"), mane=T("black"),
               ears=(.05, .12, .04, T("zebra")), tail=(.1, .45, .08, T("black"), -.15), snout=(.1, .16, .18, T("black")), hoof=T("hoof")),
          "black and white striped horse, upright mane")
    beast("coyote", "coyote", False, 87, A, "Grass", (2, 4), 0.8, 5.9, "Howl", basic(87),
          quad(L=.7, H=.3, W=.22, leg=.36, legT=.07, coat=T("tan"), legTex=T("sand"), belly=T("cream"), head=(.22, .17, .16), snout=(.14, .08, .08, T("sand")), ears=(.05, .12, .03, T("tan")),
               tail=(.35, .1, .1, T("grey"), -.08)),
          "lean tan dog, big ears, grey bushy tail")
    beast("gorehare", "Gorehare", True, 99, A, "Grass", (2, 3), 0.7, 6.0, "Growl", basic(99),
          quad(L=.7, H=.4, W=.32, leg=.3, legT=.1, coat=T("tan"), head=(.26, .24, .22), headTex=T("shaggy"), snout=(.14, .12, .14, X("pig_snout")), ears=(.05, .3, .04, T("tan")), eyes=G, mane=T("shaggy"),
               tail=(.06, .08, .08, T("white"), .02), extra=[("front", (.04, -.03, .1), (.05, .14, .035), T("ivory"), True), ("front", (.06, -.12, 0), (.1, .03, .16), T("ivory"), False)]),
          "jackrabbit + boar head and tusks, wolf jaws")
    beast("snowleopard", "snow leopard", False, 111, A, "Snow", (1, 1), 0.7, 6.0, "Growl", basic(111),
          quad(L=1.0, H=.38, W=.3, leg=.4, legT=.11, coat=T("snowleo"), belly=T("white"), head=(.25, .21, .21), snout=(.07, .08, .1, T("white")), ears=(.04, .05, .03, T("snowleo")), tail=(1.0, .12, .12, T("snowleo"), .1)),
          "smoky grey rosettes, very long thick tail")
    beast("giraffe", "giraffe", False, 123, N, "Hot", (2, 4), 0.8, 6.0, "Low", basic(123),
          quad(L=1.4, H=.65, W=.5, leg=1.4, legT=.12, coat=T("giraffe"), head=(.42, .2, .18), neck=.3, neckUp=1.6, mane=T("giraffe"), snout=(.1, .12, .14, T("tan")), ears=(.04, .1, .03, T("tan")), hoof=T("hoof"),
               tail=(.08, .6, .06, T("darkbrown"), -.25), extra=[("head", (-.08, .14, .05), (.04, .12, .04), T("darkbrown"), True)]),
          "patched tan giant, towering neck, ossicones")
    beast("waterbuffalo", "water buffalo", False, 135, N, "Lowland", (3, 6), 0.6, 5.5, "Low", basic(135),
          quad(L=1.7, H=.75, W=.7, leg=.6, legT=.17, coat=T("darkgrey"), head=(.42, .36, .34), headUp=-.1, snout=(.1, .2, .22, T("black")), ears=(.06, .07, .05, T("darkgrey")), hoof=T("hoof"),
               tail=(.1, .45, .08, T("darkgrey"), -.2), extra=[("head", (-.05, .16, .25), (.12, .08, .35), T("bark"), True), ("head", (-.2, .2, .48), (.25, .07, .08), T("bark"), True)]),
          "slate-grey ox, great swept horns")
    beast("cragmaw", "Cragmaw", True, 148, A, "Mountain", (1, 2), 0.6, 5.8, "Growl", basic(148),
          quad(L=1.0, H=.5, W=.4, leg=.48, legT=.1, coat=T("white"), head=(.4, .2, .22), headTex=T("scales"), neck=.08, neckUp=.15, snout=(.3, .1, .18, T("scales")), eyes=G, hoof=T("black"),
               tail=(.6, .12, .14, T("scales"), -.1), extra=[("head", (-.1, .14, .06), (.04, .18, .04), T("black"), True), ("front", (.0, -.07, .06), (.28, .03, .02), T("ivory"), True)]),
          "mountain goat + crocodile head and tail")
    beast("anteater", "giant anteater", False, 160, N, "Grass", (1, 1), 0.5, 5.0, "Grunt", basic(160),
          quad(L=1.2, H=.5, W=.36, leg=.4, legT=.12, coat=T("darkbrown"), legTex=T("cream"), head=(.2, .14, .14), snout=(.5, .07, .08, T("darkgrey")), ears=(.03, .04, .03, T("darkbrown")),
               tail=(.7, .45, .12, T("shaggy"), .05), extra=[("body", (.15, .05, 0), (.5, .1, .38), T("black"), False), ("body", (.25, .1, 0), (.3, .05, .39), T("white"), False)]),
          "long tube snout, black and white shoulder stripe, flag tail")
    beast("gaur", "gaur", False, 172, N, "Forest", (2, 5), 0.6, 5.6, "Low", basic(172),
          quad(L=1.8, H=.85, W=.7, leg=.75, legT=.17, coat=T("black"), legTex=T("white"), head=(.42, .36, .34), headUp=-.05, snout=(.1, .2, .22, T("darkgrey")), hump=(.35, .2, .7, T("black")), hoof=T("hoof"),
               tail=(.1, .45, .08, T("black"), -.2), extra=[("head", (-.05, .2, .24), (.06, .16, .06), T("cream"), True)]),
          "huge black forest ox, white stockings, ridge back")
    beast("hoodlynx", "Hoodlynx", True, 184, A, "Snow", (1, 1), 0.7, 6.0, "Growl", basic(184),
          quad(L=.85, H=.38, W=.3, leg=.42, legT=.1, coat=T("cheetah"), head=(.22, .2, .2), snout=(.07, .08, .1, T("white")), ears=(.04, .13, .03, T("black")), eyes=G,
               tail=(1.0, .1, .1, T("scales"), .05), extra=[("head", (-.1, .05, 0), (.06, .36, .5), T("scales"), False), ("body", (-1.45, .1, 0), (.12, .14, .14), T("scales"), False)]),
          "lynx + cobra hood and serpent tail")
    beast("slothbear", "sloth bear", False, 197, A, "Forest", (1, 1), 0.55, 5.6, "Growl", basic(197),
          quad(L=1.3, H=.7, W=.65, leg=.45, legT=.2, coat=T("black"), head=(.36, .32, .34), snout=(.18, .12, .16, T("cream")), ears=(.08, .08, .05, T("black")), mane=T("black"),
               extra=[("front", (-.15, -.3, 0), (.06, .14, .3), T("cream"), False)]),
          "shaggy black bear, pale snout, white chest V")
    beast("takin", "takin", False, 209, N, "Mountain", (3, 5), 0.55, 5.5, "Low", basic(209, WOOL),
          quad(L=1.4, H=.75, W=.6, leg=.5, legT=.15, coat=T("golden"), head=(.44, .36, .34), headUp=-.05, snout=(.14, .22, .24, T("darkbrown")), hoof=T("hoof"),
               extra=[("head", (-.05, .15, .2), (.06, .06, .2), T("black"), True), ("head", (-.12, .28, .3), (.08, .18, .05), T("black"), True)]),
          "stocky golden goat-ox, dark roman nose")
    beast("tuskapir", "Tuskapir", True, 221, N, "Lowland", (1, 2), 0.5, 5.2, "Grunt", basic(221),
          quad(L=1.5, H=.7, W=.6, leg=.45, legT=.17, coat=T("black"), belly=T("white"), head=(.38, .3, .3), headUp=-.08, snout=(.3, .1, .12, T("black")), eyes=G, mane=T("shaggy"), hoof=T("hoof"),
               extra=[("body", (-.2, .05, 0), (.7, .72, .62), T("white"), False), ("front", (.1, -.2, .14), (.4, .07, .07), T("ivory"), True)]),
          "tapir + elephant tusks + boar mane")
    beast("oryx", "oryx", False, 233, N, "Hot", (3, 6), 0.8, 6.1, "Bleat", basic(233),
          quad(L=1.2, H=.55, W=.4, leg=.7, legT=.1, coat=T("cream"), legTex=T("white"), head=(.3, .22, .2), neck=.12, neckUp=.3, snout=(.08, .12, .12, T("white")), ears=(.04, .08, .03, T("cream")), hoof=T("hoof"),
               tail=(.06, .3, .06, T("black"), -.1), extra=[("head", (-.1, .35, .05), (.04, .65, .04), T("black"), True), ("body", (0, -.15, .21), (1.1, .08, .02), T("black"), True)]),
          "pale antelope, black flank line, long straight horns")
    beast("scalegrip", "Scalegrip", True, 245, A, "Forest", (1, 2), 0.55, 5.6, "Growl", basic(245),
          quad(L=.9, H=.85, W=.7, leg=.4, legT=.2, coat=T("bark"), head=(.32, .34, .32), neckUp=.1, snout=(.08, .16, .2, T("darkgrey")), eyes=G,
               extra=[("body", (.3, 0, .42), (.22, .9, .22), T("bark"), True), ("body", (-.05, .3, 0), (.95, .3, .78), T("scales"), False), ("body", (-.75, -.1, 0), (.7, .25, .3), T("scales"), False)]),
          "gorilla + pangolin scale armour and tail")
    beast("panda", "giant panda", False, 258, N, "Forest", (1, 2), 0.5, 5.0, "Growl", basic(258),
          quad(L=1.3, H=.75, W=.7, leg=.45, legT=.22, coat=T("white"), legTex=T("black"), head=(.4, .38, .4), headUp=-.03, snout=(.12, .12, .16, T("white")), ears=(.08, .09, .06, T("black")),
               extra=[("body", (.35, .1, 0), (.35, .78, .72), T("black"), False), ("head", (.15, .04, .1), (.06, .08, .07), T("black"), True)]),
          "white bear, black legs, saddle, ears and eye patches")
    beast("plumecat", "Plumecat", True, 270, A, "Grass", (1, 2), 0.8, 6.1, "Growl", basic(270, extra=[(FE, 3, 6, 100)]),
          quad(L=1.0, H=.36, W=.28, leg=.9, legT=.07, coat=T("cheetah"), legTex=T("pink"), head=(.22, .18, .18), snout=(.07, .08, .09, T("cream")), ears=(.04, .05, .03, T("cheetah")), eyes=G, hoof=T("pink"),
               tail=(.2, .35, .45, T("black"), .1), extra=[("body", (0, .18, 0), (.8, .1, .42), T("black"), False), ("body", (-.6, .3, 0), (.15, .4, .5), T("white"), False)]),
          "cheetah + ostrich legs and plumes")
    beast("tortoise", "giant tortoise", False, 282, N, "Hot", (1, 2), 0.3, 3.0, "Grunt", basic(282),
          quad(L=1.4, H=.55, W=1.1, leg=.25, legT=.2, coat=T("moss"), legTex=T("darkgrey"), head=(.25, .2, .2), headTex=T("darkgrey"), neck=.25, neckUp=.05, headUp=-.1, snout=(.06, .08, .12, T("darkgrey")),
               tail=(.15, .08, .08, T("darkgrey"), -.15), extra=[("body", (0, .3, 0), (1.25, .3, 1.0), T("bark"), False)]),
          "great domed shell, grey wrinkled neck")
    beast("carapox", "Carapox", True, 294, A, "Snow", (1, 1), 0.55, 5.4, "Low", basic(294, WOOL),
          quad(L=1.4, H=.8, W=.75, leg=.45, legT=.15, coat=T("shaggy"), legTex=T("chitin"), head=(.36, .34, .32), headUp=-.1, snout=(.08, .16, .18, T("darkgrey")), eyes=G, hoof=T("chitin"),
               extra=[("body", (0, .4, 0), (1.5, .3, .9), T("chitin"), False), ("front", (.2, -.35, .32), (.45, .18, .16), T("chitin"), True), ("head", (-.02, .17, 0), (.18, .07, .42), T("ivory"), False)]),
          "musk ox + crab carapace and claws")
    beast("wyrmibex", "Wyrmibex", True, 306, A, "Mountain", (1, 1), 0.65, 6.0, "Growl", basic(306),
          quad(L=1.1, H=.5, W=.4, leg=.5, legT=.1, coat=T("tan"), head=(.28, .22, .2), headTex=T("scales"), neck=.15, neckUp=.25, snout=(.1, .1, .12, T("scales")), eyes=G, hoof=T("hoof"),
               tail=(1.4, .15, .15, T("green"), -.1), extra=[("head", (-.05, .2, .07), (.06, .2, .05), T("bark"), True), ("head", (-.2, .3, .07), (.3, .06, .05), T("bark"), True), ("head", (-.12, .05, 0), (.04, .35, .55), T("red"), False)]),
          "ibex + dragon frill, scaled head and serpent tail")
    beast("aurochs", "aurochs", False, 319, N, "Grass", (3, 5), 0.6, 5.6, "Low", basic(319),
          quad(L=1.9, H=.85, W=.7, leg=.75, legT=.18, coat=T("black"), head=(.42, .36, .34), headUp=-.05, snout=(.1, .2, .22, T("darkgrey")), mane=T("darkbrown"), hoof=T("hoof"),
               tail=(.1, .5, .08, T("black"), -.2), extra=[("body", (0, .38, 0), (1.5, .08, .3), T("cream"), False), ("head", (-.05, .2, .3), (.06, .06, .3), T("cream"), True), ("head", (.05, .32, .45), (.06, .2, .06), T("cream"), True)]),
          "great black wild ox, pale back stripe, forward horns")
    beast("tigrizzly", "Tigrizzly", True, 331, A, "Forest", (1, 1), 0.6, 5.9, "Growl", basic(331),
          quad(L=1.8, H=.9, W=.85, leg=.55, legT=.24, coat=T("tiger"), head=(.46, .4, .42), headUp=-.05, snout=(.18, .16, .2, T("white")), ears=(.08, .08, .05, T("tiger")), hump=(.35, .18, .55, T("brown")), eyes=G,
               extra=[("front", (.08, -.25, .08), (.04, .3, .04), T("ivory"), True)]),
          "grizzly body + tiger stripes + sabre fangs")
    beast("armadhorn", "Armadhorn", True, 343, N, "Hot", (1, 2), 0.45, 5.0, "Low", basic(343),
          quad(L=2.2, H=.95, W=.95, leg=.55, legT=.28, coat=T("bark"), belly=T("pink"), head=(.55, .4, .42), headUp=-.25, snout=(.2, .28, .34, T("bark")), eyes=G, hoof=T("darkgrey"),
               tail=(1.0, .3, .3, T("bark"), -.1), extra=[("body", (0, .45, 0), (2.0, .2, 1.05), T("grey"), False), ("body", (-.5, .5, 0), (.25, .25, 1.08), T("bark"), False), ("body", (.5, .5, 0), (.25, .25, 1.08), T("bark"), False),
                                                       ("front", (.15, .2, 0), (.12, .45, .12), T("ivory"), False), ("body", (-2.15, .3, 0), (.35, .35, .5), T("ivory"), False)]),
          "rhino + armadillo bands + club tail")
    beast("woollyrhino", "woolly rhinoceros", False, 355, N, "Snow", (1, 2), 0.55, 5.6, "Low", basic(355, WOOL),
          quad(L=2.2, H=1.0, W=.95, leg=.55, legT=.3, coat=T("shaggy"), head=(.6, .45, .45), headUp=-.25, snout=(.2, .3, .36, T("darkbrown")), ears=(.07, .12, .05, T("shaggy")), hoof=T("darkgrey"),
               extra=[("front", (.15, .25, 0), (.1, .55, .1), T("ivory"), False), ("body", (0, -.35, 0), (2.1, .35, 1.0), T("darkbrown"), False), ("body", (.4, .55, 0), (.6, .2, .6), T("shaggy"), False)]),
          "shaggy brown rhino, long front horn, shoulder hump")
    beast("basiliskunk", "Basiliskunk", True, 368, A, "Lowland", (1, 2), 0.6, 5.8, "Growl", basic(368),
          quad(L=1.6, H=.45, W=.55, leg=.25, legT=.15, coat=T("scales"), head=(.3, .26, .28), headTex=T("black"), snout=(.12, .1, .14, T("black")), eyes=G, ears=(.04, .05, .03, T("black")),
               tail=(1.0, .7, .5, T("black"), .4), extra=[("body", (0, .24, 0), (1.6, .06, .2), T("white"), False), ("body", (-1.6, .65, 0), (.6, .1, .2), T("white"), False)]),
          "skunk head and plume tail + basilisk body")
    beast("antlerwyrm", "Antlerwyrm", True, 380, A, "Lowland", (1, 1), 0.6, 5.8, "Low", basic(380),
          quad(L=1.0, H=.7, W=.55, leg=1.0, legT=.14, coat=T("darkbrown"), legTex=T("tan"), head=(.5, .3, .26), neck=.2, neckUp=.15, headUp=0, snout=(.14, .2, .22, T("darkbrown")), eyes=G, hoof=T("hoof"),
               extra=[("head", (-.1, .28, .42), (.35, .05, .4), T("cream"), True), ("body", (-.9, -.45, 0), (1.0, .35, .4), T("green"), False), ("body", (-1.7, -.8, .3), (.9, .25, .25), T("scales"), False), ("body", (-2.3, -.92, .55), (.5, .15, .15), T("green"), False)]),
          "moose front + great serpent coils behind")
    beast("gorgox", "Gorgox", True, 392, A, "Grass", (1, 1), 0.6, 5.8, "Low", basic(392),
          quad(L=1.8, H=.85, W=.75, leg=.65, legT=.18, coat=T("darkbrown"), head=(.44, .4, .38), headUp=-.15, snout=(.1, .2, .22, T("black")), eyes=G, hump=(.35, .35, .8, T("shaggy")), hoof=T("hoof"),
               extra=[("head", (-.1, .28, .15), (.06, .3, .06), T("green"), True), ("head", (-.2, .3, 0), (.06, .32, .06), T("green"), False), ("head", (-.18, .3, .27), (.05, .25, .05), T("scales"), True), ("head", (-.05, .18, .24), (.06, .12, .06), T("black"), True)]),
          "bison + a gorgon's mane of serpents")
    beast("burrowmaw", "Burrowmaw", True, 404, A, "Cave", (1, 2), 0.55, 5.6, "Growl", basic(404),
          quad(L=1.8, H=.55, W=.6, leg=.2, legT=.12, coat=T("darkgrey"), legTex=T("chitin"), head=(.4, .35, .4), headTex=T("pink"), snout=(.15, .2, .24, T("pink")), eyes=G,
               extra=[("front", (.04, 0, .12), (.06, .06, .3), T("pink"), True), ("body", (-.55, -.22, .34), (.08, .2, .08), T("chitin"), True), ("body", (.55, -.22, .34), (.08, .2, .08), T("chitin"), True), ("body", (0, .25, 0), (1.7, .1, .45), T("chitin"), False)]),
          "star-nosed mole + centipede legs and plates")
    beast("smilodon", "smilodon", False, 416, A, "Grass", (1, 2), 0.7, 6.0, "Growl", basic(416),
          quad(L=1.5, H=.58, W=.48, leg=.55, legT=.16, coat=T("golden"), belly=T("cream"), head=(.36, .3, .32), snout=(.1, .14, .17, T("cream")), ears=(.05, .05, .04, T("golden")),
               tail=(.25, .08, .08, T("golden"), .05), extra=[("front", (.04, -.25, .07), (.04, .3, .03), T("ivory"), True)]),
          "heavy golden cat, bob tail, sabre teeth")
    beast("hyenadon", "Hyenadon", True, 429, A, "Hot", (2, 3), 0.8, 6.0, "Howl", basic(429),
          quad(L=1.0, H=.45, W=.34, leg=.48, legT=.1, coat=T("hyena"), head=(.4, .2, .22), headTex=T("scales"), neckUp=.05, snout=(.3, .1, .16, T("scales")), eyes=G, mane=T("darkbrown"),
               tail=(.6, .1, .12, T("scales"), -.1), extra=[("body", (.2, .12, 0), (.5, .17, .36), T("hyena"), False), ("front", (0, -.06, .06), (.28, .03, .02), T("ivory"), True)]),
          "hyena + crocodile head and tail")
    beast("yetigoat", "Yetigoat", True, 441, A, "Snow", (1, 2), 0.55, 5.6, "Growl", basic(441, WOOL),
          quad(L=.9, H=.95, W=.75, leg=.45, legT=.22, coat=T("white"), head=(.34, .36, .34), headTex=T("frost"), neckUp=.1, snout=(.08, .16, .2, T("grey")), eyes=G,
               extra=[("body", (.3, 0, .46), (.24, 1.0, .24), T("white"), True), ("head", (-.08, .2, .2), (.2, .2, .1), X("cow_horn"), True), ("body", (0, -.4, 0), (1.0, .3, .8), T("shaggy"), False)]),
          "white ape + goat horns + yak skirt")
    beast("megatherium", "megatherium", False, 453, N, "Forest", (1, 2), 0.4, 4.5, "Low", basic(453),
          quad(L=1.8, H=1.2, W=1.1, leg=.5, legT=.32, coat=T("shaggy"), head=(.45, .42, .42), neckUp=.2, snout=(.15, .2, .24, T("darkbrown")), biped=False,
               tail=(.8, .35, .35, T("shaggy"), -.3), extra=[("body", (.5, .1, .62), (.28, 1.0, .28), T("shaggy"), True), ("front", (.3, -1.2, .62), (.05, .1, .2), T("ivory"), True)]),
          "giant shaggy ground sloth, hooked claws")
    beast("dunestrider", "Dunestrider", True, 465, A, "Hot", (1, 2), 0.7, 5.8, "Low", basic(465, extra=[(FE, 2, 4, 100)]),
          quad(L=1.3, H=.6, W=.5, leg=1.0, legT=.12, coat=T("sand"), head=(.22, .2, .18), headTex=T("pink"), neck=.4, neckUp=.5, snout=(.1, .07, .08, X("eagle_beak")), eyes=G, hoof=T("tan"), mane=T("black"),
               hump=(-.05, .35, .5, T("sand")), tail=(.12, .12, .12, T("chitin"), .3), extra=[("body", (-.75, .7, 0), (.12, .7, .12), T("chitin"), False), ("body", (-.5, 1.05, 0), (.5, .12, .12), T("chitin"), False)]),
          "camel + vulture neck + scorpion tail")
    beast("gloomstalker", "Gloomstalker", True, 477, A, "Cave", (1, 1), 0.6, 6.0, "Growl", basic(477),
          quad(L=1.5, H=.75, W=.75, leg=.5, legT=.2, coat=T("purple"), head=(.42, .36, .38), snout=(.14, .14, .18, T("black")), eyes=G, ears=(.06, .25, .12, X("boss_wing")),
               extra=[("body", (0, .3, .4), (.9, .03, .7), X("boss_wing"), True), ("body", (.3, -.1, .7), (.1, .1, .6), T("black"), True), ("body", (-.2, -.1, .7), (.1, .1, .6), T("black"), True), ("front", (-.01, .1, .05), (.03, .05, .05), G, True)]),
          "bear + bat wings and ears + spider legs and eyes")
    beast("hornasp", "Hornasp", True, 490, A, "Lowland", (1, 1), 0.55, 5.8, "Growl", basic(490),
          quad(L=2.2, H=.95, W=.9, leg=.6, legT=.28, coat=T("bark"), head=(.5, .35, .4), headTex=T("scales"), headUp=-.1, neck=.3, neckUp=.3, mane=T("scales"), snout=(.2, .2, .26, T("scales")), eyes=G, hoof=T("darkgrey"),
               extra=[("head", (-.15, .05, 0), (.06, .55, .8), T("teal"), False), ("front", (.1, .22, 0), (.1, .35, .1), T("ivory"), False)]),
          "rhino + cobra neck and hood")
    beast("thundertusk", "Thundertusk", True, 502, A, "Grass", (1, 1), 0.6, 5.6, "Low", basic(502),
          quad(L=2.6, H=1.4, W=1.3, leg=1.2, legT=.4, coat=T("darkgrey"), head=(.8, .8, .8), headUp=-.1, eyes=G, mane=T("shaggy"), snout=(.2, .3, .3, X("pig_snout")), hoof=T("bark"),
               extra=[("head", (-.1, 0, .55), (.08, .8, .6), T("darkgrey"), True), ("front", (.25, -.4, .3), (.7, .1, .1), T("ivory"), True), ("head", (-.2, .3, .5), (.3, .3, .12), X("cow_horn"), True)]),
          "elephant + boar snout and mane + ram horns")
    beast("fenrisk", "Fenrisk", True, 514, A, "Snow", (2, 3), 0.8, 6.1, "Howl", basic(514),
          quad(L=1.3, H=.55, W=.45, leg=.6, legT=.13, coat=T("frost"), legTex=T("grey"), head=(.32, .28, .26), snout=(.18, .13, .14, T("grey")), eyes=G, ears=(.06, .14, .04, T("frost")), mane=T("white"),
               tail=(.5, .12, .12, T("frost"), .05), extra=[("front", (-.2, .05, .32), (.3, .2, .2), T("frost"), True), ("front", (-.05, .05, .4), (.12, .08, .1), T("grey"), True)]),
          "huge frost wolf with three heads")
    beast("cragtitan", "Cragtitan", True, 526, A, "Mountain", (1, 1), 0.5, 5.2, "Growl", basic(526),
          quad(L=1.2, H=1.2, W=1.0, leg=.55, legT=.3, coat=T("darkgrey"), head=(.42, .44, .42), neckUp=.1, snout=(.1, .2, .26, T("grey")), eyes=G,
               extra=[("body", (.4, 0, .62), (.32, 1.2, .32), T("darkgrey"), True), ("body", (-.1, .45, 0), (1.3, .45, 1.15), T("moss"), False), ("front", (.0, .3, 0), (.12, .45, .12), T("ivory"), False)]),
          "great ape + rhino horn + tortoise shell")
    beast("umbramole", "Umbramole", True, 538, A, "Cave", (1, 1), 0.5, 5.4, "Growl", basic(538),
          quad(L=2.0, H=.8, W=.85, leg=.3, legT=.25, coat=T("black"), belly=T("purple"), head=(.5, .45, .5), headTex=T("purple"), snout=(.2, .25, .3, T("pink")), eyes=G,
               tail=(.8, .2, .2, T("chitin"), .1), extra=[("front", (-.1, -.3, .45), (.3, .08, .25), T("ivory"), True), ("body", (0, .45, 0), (1.8, .12, .6), X("boss_scales"), False)]),
          "giant shadow mole + scorpion tail + scaled back")
    beast("sunmane", "Sunmane", True, 551, A, "Hot", (1, 1), 0.7, 6.0, "Growl", basic(551, extra=[(FE, 4, 7, 100)]),
          quad(L=1.7, H=.6, W=.5, leg=.62, legT=.16, coat=T("golden"), belly=T("cream"), head=(.34, .3, .28), headTex=X("eagle_white"), snout=(.14, .1, .12, X("eagle_beak")), eyes=G, mane=T("orange"),
               tail=(.9, .07, .07, T("golden"), .05), extra=[("head", (-.1, 0, 0), (.26, .7, .7), T("orange"), False), ("head", (-.1, .18, .2), (.18, .18, .08), X("cow_horn"), True), ("body", (0, .2, .3), (1.0, .45, .05), X("eagle_feather"), True)]),
          "lion + eagle head and wings + ram horns, blazing mane")
    beast("mirejaw", "Mirejaw", True, 563, A, "Lowland", (1, 1), 0.5, 5.6, "Low", basic(563),
          quad(L=2.4, H=1.0, W=1.2, leg=.4, legT=.3, coat=T("olive"), belly=T("cream"), head=(.65, .5, .8), headTex=T("scales"), headUp=-.25, snout=(.6, .25, .6, T("scales")), eyes=G,
               tail=(1.6, .3, .35, X("croc_skin"), -.2), extra=[("body", (0, .5, 0), (2.0, .1, .8), T("moss"), False), ("front", (0, -.1, .25), (.5, .04, .04), T("ivory"), True)]),
          "hippo + crocodile jaws and tail + toad hide")
    beast("frostmammut", "Frostmammut", True, 575, A, "Snow", (1, 1), 0.55, 5.6, "Low", basic(575, WOOL),
          quad(L=2.8, H=1.5, W=1.35, leg=1.25, legT=.44, coat=T("frost"), head=(.85, .85, .85), headUp=-.1, eyes=G, mane=T("white"), hoof=T("grey"),
               extra=[("head", (-.1, 0, .58), (.08, .8, .6), T("frost"), True), ("front", (.35, -.45, .26), (.8, .1, .1), T("ivory"), True), ("front", (.1, -.7, 0), (.22, .9, .22), T("frost"), False),
                      ("body", (0, .8, 0), (2.4, .25, .5), T("blue"), False), ("head", (-.15, .5, .2), (.2, .3, .1), T("ivory"), True)]),
          "mammoth + polar bear coat + ice ridge and horns")
    beast("titanhart", "Titanhart", True, 587, A, "Forest", (1, 1), 0.7, 6.0, "Low", basic(587),
          quad(L=2.0, H=.9, W=.8, leg=1.1, legT=.2, coat=T("brown"), belly=T("tan"), head=(.5, .38, .32), neck=.3, neckUp=.5, mane=T("shaggy"), snout=(.14, .2, .2, T("darkbrown")), eyes=G, hoof=T("hoof"),
               tail=(1.6, .2, .2, T("green"), -.2), extra=[("head", (-.08, .5, .2), (.06, .6, .06), X("boss_antler"), True), ("head", (-.15, .75, .4), (.06, .06, .45), X("boss_antler"), True), ("head", (.1, .7, .3), (.3, .06, .06), X("boss_antler"), True),
                                                       ("body", (.3, .3, 0), (.8, .3, .85), T("brown"), False)]),
          "giant stag + bear shoulders + serpent tail")
    beast("worldspine", "Worldspine", True, 600, A, "Mountain", (1, 1), 0.45, 5.4, "Low", basic(600),
          quad(L=2.8, H=1.2, W=1.4, leg=.6, legT=.4, coat=T("ember"), belly=T("bark"), head=(.7, .55, .65), headTex=T("bark"), headUp=-.2, snout=(.3, .3, .5, T("scales")), eyes=G, hoof=T("black"),
               tail=(2.0, .35, .4, T("ember"), -.1), extra=[("body", (0, .6, 0), (2.6, .25, 1.4), T("bark"), False), ("body", (-.8, .9, 0), (.25, .45, .1), T("ivory"), False), ("body", (0, .95, 0), (.25, .55, .1), T("ivory"), False),
                                                         ("body", (.8, .9, 0), (.25, .45, .1), T("ivory"), False), ("front", (.15, .25, 0), (.14, .55, .14), T("ivory"), False)]),
          "armadillo shell + dragon back spines + rhino horn, ember hide")
    beast("fennec", "fennec fox", False, 7, S, "Desert", (1, 3), 0.6, 6.2, "Small", basic(7),
          quad(L=.4, H=.2, W=.16, leg=.16, legT=.05, coat=T("sand"), belly=T("cream"), head=(.15, .13, .13), snout=(.08, .05, .05, T("cream")), ears=(.05, .17, .03, T("sand")),
               tail=(.3, .09, .09, T("tan"), .05), eyes=X("chicken_eye"), extra=[("body", (-.52, .1, 0), (.07, .08, .08), T("black"), False)]),
          "small sand fox, huge ears, black-tipped tail")
    beast("sandlizard", "sand lizard", False, 19, S, "Desert", (1, 3), 0.5, 5.5, "Small", basic(19),
          quad(L=.6, H=.12, W=.2, leg=.07, legT=.05, coat=T("sand"), belly=T("cream"), head=(.14, .08, .12), headUp=-.04, snout=(.06, .04, .08, T("tan")),
               tail=(.6, .06, .06, T("sand"), -.03), eyes=X("chicken_eye"), extra=[("body", (0, .07, 0), (.5, .02, .12), T("orange"), False)]),
          "low sandy lizard, orange back stripe, long tail")
    beast("dunescarab", "dune scarab", False, 33, N, "Desert", (2, 4), 0.4, 3.5, "Small", basic(33),
          quad(L=.7, H=.3, W=.55, leg=.12, legT=.05, coat=T("chitin"), head=(.18, .14, .3), headTex=T("black"), snout=(.1, .05, .26, T("golden")), eyes=X("chicken_eye"),
               extra=[("body", (0, .16, 0), (.66, .06, .5), T("teal"), False), ("front", (.05, .05, .12), (.18, .03, .03), T("black"), True), ("front", (.05, .05, -.12), (.18, .03, .03), T("black"), True)]),
          "dog-sized beetle, glossy blue-green shell, golden horn")
    beast("rattlesnake", "rattlesnake", False, 58, A, "Desert", (1, 1), 0.4, 4.8, "Small", basic(58),
          quad(L=1.4, H=.12, W=.14, leg=.01, legT=.02, coat=T("leopard"), belly=T("cream"), head=(.16, .08, .12), headUp=.0, snout=(.05, .04, .08, T("tan")),
               tail=(.4, .07, .07, T("leopard"), -.02), eyes=X("chicken_eye"), extra=[("body", (-.95, .08, 0), (.08, .12, .08), T("ivory"), False)]),
          "long blotched snake, ivory rattle")
    beast("addax", "addax", False, 92, S, "Desert", (3, 6), 0.8, 6.6, "Bleat", basic(92),
          quad(L=1.2, H=.5, W=.38, leg=.6, legT=.09, coat=T("cream"), belly=T("white"), head=(.3, .2, .18), neck=.15, neckUp=.25, snout=(.08, .1, .12, T("white")), ears=(.05, .08, .03, T("cream")), hoof=T("hoof"),
               tail=(.08, .25, .06, T("tan"), -.15), extra=[("head", (-.12, .3, .05), (.04, .6, .04), T("darkbrown"), True), ("head", (.0, .08, 0), (.12, .08, .19), T("brown"), True)]),
          "pale desert antelope, long spiral horns, brown forelock")
    beast("dunestalker", "giant scorpion", False, 175, A, "Desert", (1, 2), 0.5, 5.2, "Growl", basic(175),
          quad(L=1.4, H=.35, W=.9, leg=.25, legT=.08, coat=T("chitin"), head=(.3, .2, .5), headTex=T("chitin"), snout=(.3, .1, .14, T("black")), eyes=X("chicken_eye"),
               tail=(.9, .14, .14, T("chitin"), .55), extra=[("front", (.25, -.05, .38), (.45, .12, .14), T("chitin"), True), ("front", (.25, -.05, -.38), (.45, .12, .14), T("chitin"), True),
                                                       ("body", (-1.25, 1.05, 0), (.14, .22, .1), T("red"), False)]),
          "pony-sized amber scorpion, great pincers, red sting")
    beast("duneworm", "Duneworm", True, 420, A, "Desert", (1, 1), 0.45, 5.4, "Low", basic(420, extra=[(FE, 3, 6, 100)]),
          quad(L=3.6, H=1.2, W=1.2, leg=.12, legT=.2, coat=T("sand"), belly=T("tan"), head=(.9, 1.1, 1.1), headTex=T("scales"), headUp=.3, snout=(.3, .8, .8, T("red")), eyes=X("boss_eye"),
               tail=(2.0, .9, .9, T("sand"), -.05), extra=[("front", (.08, .3, .3), (.3, .25, .12), T("ivory"), True), ("front", (.08, -.3, -.3), (.3, .25, .12), T("ivory"), True),
                                                     ("body", (-1.2, .62, 0), (.5, .08, 1.25), T("tan"), False), ("body", (.4, .62, 0), (.5, .08, 1.25), T("tan"), False)]),
          "giant sand worm + lamprey maw ringed in ivory teeth, ringed hide")
    beast("cryptgnaw", "Cryptgnaw", True, 160, A, "Dungeon", (2, 3), 0.6, 6.0, "Small", basic(160),
          quad(L=1.0, H=.4, W=.4, leg=.22, legT=.08, coat=T("darkgrey"), belly=T("pink"), head=(.3, .24, .24), snout=(.14, .1, .12, T("pink")), ears=(.05, .1, .08, T("pink")), eyes=G,
               tail=(.7, .08, .08, T("chitin"), .45), extra=[("body", (-.75, .9, 0), (.12, .12, .1), T("red"), False), ("body", (0, .22, 0), (.8, .06, .42), T("ivory"), False)]),
          "giant crypt rat + scorpion tail + bone plates")
    beast("bonewarden", "Bonewarden", True, 260, A, "Dungeon", (1, 2), 0.55, 5.6, "Low", basic(260),
          quad(L=1.6, H=.8, W=.7, leg=.6, legT=.18, coat=T("ivory"), belly=T("darkgrey"), head=(.42, .4, .38), headTex=T("ivory"), snout=(.12, .16, .2, T("darkgrey")), eyes=G, hoof=T("black"),
               tail=(.5, .08, .08, T("ivory"), -.2), extra=[("head", (-.05, .22, .22), (.22, .22, .1), X("cow_horn"), True), ("body", (0, .42, 0), (1.4, .08, .2), T("darkgrey"), False)]),
          "skeletal bull + curled ram horns, bare ribs")
    beast("ghoulmantis", "Ghoulmantis", True, 380, A, "Dungeon", (1, 2), 0.65, 6.0, "Growl", basic(380),
          quad(L=1.3, H=.6, W=.5, leg=.6, legT=.12, coat=T("olive"), belly=T("green"), head=(.36, .3, .3), headTex=T("chitin"), snout=(.2, .12, .16, T("hyena")), eyes=G, mane=T("darkbrown"),
               tail=(.3, .1, .1, T("olive"), -.1), extra=[("front", (.15, .1, .25), (.5, .08, .08), T("chitin"), True), ("front", (.45, -.15, .25), (.08, .35, .06), T("green"), True)]),
          "hyena + praying-mantis scythe arms and head")
    beast("torchmaw", "Torchmaw", True, 540, A, "Dungeon", (1, 1), 0.55, 5.8, "Growl", basic(540),
          quad(L=1.7, H=.9, W=.8, leg=.45, legT=.22, coat=T("black"), belly=T("ember"), head=(.5, .42, .44), snout=(.2, .2, .26, X("pig_snout")), eyes=G, mane=T("ember"), hoof=T("hoof"),
               tail=(.4, .1, .1, T("ember"), .1), extra=[("front", (.04, -.2, .2), (.06, .3, .05), T("ivory"), True), ("body", (0, .5, 0), (1.5, .2, .3), X("boss_quill"), False)]),
          "black boar + ember mane and quills + fire-lit maw")
    beast("vaultwyrm", "Vaultwyrm", True, 760, A, "Dungeon", (1, 1), 0.5, 5.8, "Low", basic(760, extra=[(FE, 4, 8, 100)]),
          quad(L=2.8, H=1.0, W=1.0, leg=.45, legT=.25, coat=X("boss_scales"), belly=T("golden"), head=(.6, .5, .55), headTex=X("boss_scales"), snout=(.3, .25, .35, T("darkgrey")), eyes=X("boss_eye"),
               neck=.4, neckUp=.4, tail=(1.6, .3, .3, X("boss_scales"), .1), extra=[("body", (0, .6, .8), (1.2, .04, .9), X("boss_wing"), True), ("head", (-.1, .3, .2), (.08, .4, .08), X("boss_antler"), True)]),
          "drake of the vault: dragon body, antlers, golden belly, wings")
    # The wanderers (Land::Any): levels 5 to 50 on any dry land of every biome, so each stretch of the world has fights for
    # those levels whatever beasts of its own its biome has.
    beast("giantrat", "giant rat", False, 5, N, "Any", (2, 4), 0.5, 5.0, "Small", basic(5),
          quad(L=.5, H=.22, W=.22, leg=.08, legT=.06, coat=T("darkgrey"), belly=T("grey"), head=(.18, .14, .14), snout=(.08, .06, .07, T("pink")), ears=(.05, .06, .02, T("pink")),
               tail=(.45, .04, .04, T("pink"), .0), eyes=X("chicken_eye")),
          "dog-sized grey rat, pink ears and tail")
    beast("feraldog", "feral dog", False, 10, A, "Any", (2, 4), 0.8, 5.8, "Howl", basic(10),
          quad(L=.75, H=.32, W=.26, leg=.35, legT=.08, coat=T("brown"), legTex=T("darkbrown"), belly=T("cream"), head=(.24, .2, .18), snout=(.12, .09, .1, T("black")), ears=(.05, .09, .03, T("darkbrown")),
               tail=(.3, .06, .06, T("brown"), .08), extra=[("body", (-.1, .12, .06), (.25, .1, .16), T("black"), False)]),
          "scruffy brown dog, black saddle patch and muzzle")
    def spider(coat, fang, mark):
        # quad's four legs out and eight in: each a strut out from the body at the knee's height and an upright leg from
        # it down to the ground, so all eight walk (Client/gait.hpp's many-legged wave).
        leg, H = .22, .22
        parts, look, _, _ = quad(L=.4, H=H, W=.32, leg=leg, legT=.05, coat=coat, head=(.18, .16, .24), headUp=-.04, snout=(.04, .06, .14, fang), eyes=BE,
                                 extra=[("body", (-.36, .06, 0), (.4, .34, .44), coat, False), ("body", (-.4, .24, 0), (.2, .03, .2), mark, False)])
        parts = [p for p in parts if p[4] == 0]
        knee = leg + H / 2 + .14
        for i, (x, out) in enumerate(((.17, .44), (.06, .5), (-.05, .5), (-.15, .44))):
            for side in (1, -1):
                parts.append(((x, knee, side * (.16 + out) / 2), (.05, .05, out - .16), coat, False, 0))
                parts.append(((x, knee / 2, side * out), (.05, knee, .05), coat, False, 1 if (i + (side > 0)) % 2 else -1))
        return parts, look, .55, round(max(knee, leg + H / 2 + .23) + .05, 2)
    beast("giantspider", "giant spider", False, 15, A, "Any", (1, 3), 0.6, 5.5, "Small", basic(15, bones=False),
          spider(T("black"), T("red"), T("red")),
          "giant black spider, eight jointed legs, red fangs, round abdomen with a red mark")
    beast("wildcat", "wildcat", False, 21, A, "Any", (1, 1), 0.6, 5.9, "Growl", basic(21),
          quad(L=.6, H=.26, W=.22, leg=.22, legT=.07, coat=T("grey"), belly=T("cream"), head=(.18, .16, .17), snout=(.05, .06, .08, T("pink")), ears=(.04, .07, .03, T("grey")),
               tail=(.35, .08, .08, T("darkgrey"), .05), extra=[("body", (0, .13, 0), (.5, .02, .06), T("black"), False)]),
          "tabby grey cat, black back stripe, thick dark tail")
    beast("briarhog", "Briarhog", True, 27, N, "Any", (2, 3), 0.55, 4.6, "Grunt", basic(27),
          quad(L=.95, H=.5, W=.45, leg=.25, legT=.12, coat=T("darkbrown"), belly=T("brown"), head=(.32, .3, .3), snout=(.12, .12, .14, X("pig_snout")), ears=(.05, .08, .04, T("darkbrown")), hoof=T("hoof"), eyes=BE,
               tail=(.1, .04, .04, T("darkbrown"), .05), extra=[("body", (0, .28, 0), (.8, .14, .36), T("bark"), False), ("body", (0, .38, 0), (.6, .1, .1), T("moss"), False),
                                                         ("front", (.02, -.12, .15), (.05, .14, .04), T("ivory"), True)]),
          "boar + bramble-bark back grown with moss, thorny tusks")
    beast("direwolf", "dire wolf", False, 33, A, "Any", (2, 4), 0.9, 6.0, "Howl", basic(33),
          quad(L=1.1, H=.45, W=.38, leg=.5, legT=.12, coat=T("darkgrey"), belly=T("grey"), head=(.32, .28, .26), snout=(.16, .12, .14, T("black")), ears=(.06, .12, .04, T("darkgrey")),
               tail=(.45, .1, .1, T("darkgrey"), .05), mane=T("shaggy")),
          "huge dark grey wolf, shaggy ruff")
    beast("mossback", "Mossback", True, 40, N, "Any", (1, 2), 0.5, 5.2, "Low", basic(40),
          quad(L=1.5, H=.75, W=.85, leg=.4, legT=.2, coat=T("brown"), head=(.42, .36, .38), snout=(.14, .14, .18, T("darkbrown")), ears=(.07, .07, .05, T("brown")), eyes=BE,
               extra=[("body", (-.05, .38, 0), (1.4, .3, .95), T("bark"), False), ("body", (-.05, .56, 0), (1.1, .12, .75), T("moss"), False)]),
          "brown bear + domed tortoise shell grown over with moss")
    beast("rockjaw", "Rockjaw", True, 48, A, "Any", (1, 2), 0.5, 5.6, "Growl", basic(48),
          quad(L=1.2, H=.45, W=.6, leg=.25, legT=.14, coat=T("grey"), legTex=T("black"), belly=T("black"), head=(.34, .26, .3), headTex=X("croc_skin"), snout=(.35, .12, .22, X("croc_skin")), eyes=BE,
               tail=(.35, .12, .18, T("grey"), 0), extra=[("body", (-.1, .26, 0), (1.0, .1, .5), T("darkgrey"), False), ("front", (.1, -.08, .08), (.3, .04, .03), T("ivory"), True)]),
          "badger + crocodile jaws + stone plates on its back")
