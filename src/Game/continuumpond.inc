// The pond (tools/continuum/worlds/pond.world.json, a world made by the game Suikoi), kept in the program so any server
// can build it: /continuum pond. hiili_continuumprobe checks it is the kit's copy.
R"json({
  "schema": "continuum.content/0",
  "game": "suikoi",
  "kind": "world",
  "id": "the-pond",
  "name": "The pond",
  "origin": {
    "author": "0xccgg",
    "parent": null,
    "game": "suikoi",
    "supersedes": "walrus:A290nod1GDv3FJ_Lz9QCaUd4m2r_ISaS2foZe3GV6S0"
  },
  "published": "2026-12-03T12:00:00Z",
  "license": "CC-BY-4.0",
  "body": {
    "world": "continuum.world/0",
    "vocab": "continuum.vocab/0",
    "description": "A quiet koi pond with a wooden dock and a path into the trees. Koi drift under lily pads; paper lanterns float on the water at dusk.",
    "rating": "everyone",
    "start": "dock",
    "hints": {
      "palette": [
        "#1f4e5f",
        "#e9e4d4",
        "#d9542b",
        "#f2b544",
        "#2d6a4f"
      ],
      "mood": "calm, dusk, warm lantern light",
      "style": "washi paper, soft ink outlines"
    },
    "places": [
      {
        "id": "dock",
        "name": "The dock",
        "description": "Weathered grey planks running out over the water. A good spot to fish or wait for friends.",
        "size": "small",
        "exits": [
          {
            "to": "pond",
            "dir": "n",
            "description": "Off the end of the dock, the open pond."
          },
          {
            "to": "path",
            "dir": "s",
            "description": "Back up the bank to the path."
          }
        ],
        "things": [
          {
            "id": "dock-planks",
            "is": "structure",
            "name": "Dock",
            "description": "Wide grey planks on wooden posts, running from the bank out over the water.",
            "at": {
              "x": 0.5,
              "y": 0.6
            }
          },
          {
            "id": "dock-water",
            "is": "water",
            "name": "Pond edge",
            "description": "Dark green water lapping at the dock posts. Koi come close here.",
            "at": {
              "x": 0.5,
              "y": 0.15
            },
            "verbs": [
              "fish"
            ],
            "table": "pond-catch"
          },
          {
            "id": "dock-bench",
            "is": "seat",
            "name": "Bench",
            "description": "A low wooden bench at the end of the dock.",
            "at": {
              "x": 0.25,
              "y": 0.4
            }
          },
          {
            "id": "dock-sign",
            "is": "sign",
            "name": "Notice",
            "description": "A small painted sign: 'Catch and keep one koi a day. Be kind to the ducks.'",
            "at": {
              "x": 0.78,
              "y": 0.75
            }
          },
          {
            "id": "dock-lantern",
            "is": "suikoi/lantern",
            "like": "light",
            "name": "Floating lantern",
            "description": "A round paper lantern floating on the water beside the dock, glowing warm orange.",
            "at": {
              "x": 0.75,
              "y": 0.2
            }
          }
        ]
      },
      {
        "id": "pond",
        "name": "The pond",
        "description": "Open water ringed with reeds. Lily pads in the middle; koi drift underneath.",
        "size": "medium",
        "exits": [
          {
            "to": "dock",
            "dir": "s",
            "description": "Back to the dock."
          }
        ],
        "things": [
          {
            "id": "pond-water",
            "is": "water",
            "name": "Pond",
            "description": "Still, deep green water.",
            "at": {
              "x": 0.5,
              "y": 0.5
            },
            "verbs": [
              "fish"
            ],
            "table": "pond-catch"
          },
          {
            "id": "pond-koi",
            "is": "suikoi/koi",
            "like": "creature",
            "name": "Koi",
            "description": "A small school of koi: white with red patches, black and orange, one gold.",
            "at": {
              "x": 0.45,
              "y": 0.45
            },
            "count": 5,
            "components": {
              "suikoi/koi": {
                "school": true
              }
            }
          },
          {
            "id": "pond-lilies",
            "is": "plant",
            "name": "Lily pads",
            "description": "Round green lily pads with a few pink flowers.",
            "at": {
              "x": 0.6,
              "y": 0.35
            },
            "count": 7
          },
          {
            "id": "pond-reeds",
            "is": "plant",
            "name": "Reeds",
            "description": "Tall reeds along the far bank.",
            "at": {
              "x": 0.5,
              "y": 0.05
            }
          },
          {
            "id": "pond-lantern",
            "is": "suikoi/lantern",
            "like": "light",
            "name": "Floating lantern",
            "description": "A round paper lantern floating on the water, glowing warm orange.",
            "at": {
              "x": 0.3,
              "y": 0.6
            },
            "count": 3
          }
        ]
      },
      {
        "id": "path",
        "name": "The path",
        "description": "A dirt path between maple trees, leading down to the pond.",
        "size": "medium",
        "exits": [
          {
            "to": "dock",
            "dir": "n",
            "description": "Down the bank to the dock."
          },
          {
            "to": "forest:clearing",
            "dir": "w",
            "description": "Off the path, under the maples, into the woods."
          }
        ],
        "things": [
          {
            "id": "path-trail",
            "is": "path",
            "name": "Path",
            "description": "Packed dirt with roots crossing it.",
            "at": {
              "x": 0.5,
              "y": 0.5
            }
          },
          {
            "id": "path-maples",
            "is": "plant",
            "name": "Maple trees",
            "description": "Red and orange maples on both sides of the path.",
            "at": {
              "x": 0.2,
              "y": 0.4
            },
            "count": 4
          },
          {
            "id": "path-rock",
            "is": "rock",
            "name": "Mossy rock",
            "description": "A big rock covered in moss.",
            "at": {
              "x": 0.8,
              "y": 0.6
            }
          },
          {
            "id": "path-keeper",
            "is": "npc",
            "name": "Pond keeper",
            "description": "An old keeper with a straw hat who knows every koi by name.",
            "at": {
              "x": 0.65,
              "y": 0.3
            }
          }
        ]
      }
    ],
    "doors": [
      {
        "id": "dock-door",
        "place": "dock",
        "at": {
          "x": 0.5,
          "y": 0.9
        },
        "description": "Where visitors step onto the dock from another world."
      },
      {
        "id": "savanna-gate",
        "place": "path",
        "at": {
          "x": 0.9,
          "y": 0.5
        },
        "description": "A gap in the maples where warm wind blows in from a golden savanna.",
        "link": {
          "world": "custard-savanna/world:the-savanna",
          "door": "pond-gate",
          "description": "To the Custard savanna"
        }
      }
    ],
    "tables": {
      "pond-catch": {
        "roll": "continuum.roll/0",
        "verb": "fish",
        "entries": [
          {
            "weight": 30,
            "nothing": true,
            "description": "A nibble, then nothing."
          },
          {
            "weight": 40,
            "thing": {
              "is": "suikoi/koi",
              "like": "creature",
              "name": "Kohaku",
              "description": "White koi with red patches.",
              "components": {
                "holdable": {},
                "suikoi/koi": {
                  "generation": 1,
                  "variety": "kohaku"
                }
              }
            },
            "size": {
              "min": 18,
              "max": 42,
              "unit": "cm"
            }
          },
          {
            "weight": 20,
            "thing": {
              "is": "suikoi/koi",
              "like": "creature",
              "name": "Sanke",
              "description": "White koi with red and black patches.",
              "components": {
                "holdable": {},
                "suikoi/koi": {
                  "generation": 1,
                  "variety": "sanke"
                }
              }
            },
            "size": {
              "min": 20,
              "max": 45,
              "unit": "cm"
            }
          },
          {
            "weight": 12,
            "thing": {
              "is": "suikoi/koi",
              "like": "creature",
              "name": "Showa",
              "description": "Black koi with red and white patches.",
              "components": {
                "holdable": {},
                "suikoi/koi": {
                  "generation": 1,
                  "variety": "showa"
                }
              }
            },
            "size": {
              "min": 22,
              "max": 48,
              "unit": "cm"
            }
          },
          {
            "weight": 6,
            "thing": {
              "is": "suikoi/koi",
              "like": "creature",
              "name": "Ogon",
              "description": "A metallic gold koi that shines in the light.",
              "components": {
                "holdable": {},
                "suikoi/koi": {
                  "generation": 1,
                  "variety": "ogon"
                }
              }
            },
            "size": {
              "min": 25,
              "max": 55,
              "unit": "cm"
            }
          },
          {
            "weight": 12,
            "thing": {
              "is": "item",
              "name": "Old sandal",
              "description": "A soggy straw sandal."
            },
            "variants": [
              "Left sandal",
              "Right sandal"
            ]
          }
        ]
      }
    },
    "takeout": [
      {
        "from": "table:pond-catch",
        "description": "Keep anything you catch."
      }
    ],
    "chunks": [
      {
        "id": "forest",
        "ref": "suikoi/world:the-pond#forest",
        "description": "The maple woods west of the path.",
        "places": [
          "clearing",
          "old-maple"
        ]
      }
    ]
  }
}
)json"
