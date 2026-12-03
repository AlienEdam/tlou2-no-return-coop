#pragma once
#include <array>
#include <span>
#include "look_catalog.hpp"
namespace nr {
// Generated from current-build character metadata; see research/2026-11-02-appearance.
inline constexpr const char* AppearancePackages[] = {
    "abby",
    "abby-80s-body",
    "abby-80s-head",
    "abby-arm",
    "abby-arm-back-tanktop",
    "abby-arm-straps",
    "abby-backpack",
    "abby-backpack-straps-cloth",
    "abby-badlands-belt-cloth",
    "abby-badlands-body",
    "abby-badlands-hair",
    "abby-badlands-head",
    "abby-badlands-holster",
    "abby-badlands-scarf-cloth",
    "abby-bandage-bicep-l",
    "abby-bandage-bicep-l-80s",
    "abby-bandage-bicep-l-badlands",
    "abby-bandage-forearm-r",
    "abby-bandage-forearm-r-80s",
    "abby-base-hair",
    "abby-braid-80s-cloth",
    "abby-braid-cloth",
    "abby-braid-cloth-skel",
    "abby-braid-nocloth",
    "abby-chain-cloth",
    "abby-collision-no-backpack",
    "abby-default-jacket",
    "abby-default-nobackpack-jacket",
    "abby-default-nobackpack-jacket-sleeves-up",
    "abby-default-shirt-tail-under-jacket",
    "abby-head",
    "abby-hoop-earring-cloth",
    "abby-jacket-alt-body",
    "abby-jacket-backpack",
    "abby-jacket-bandage-bicep-l",
    "abby-jacket-bandage-forearm-r",
    "abby-jacket-body",
    "abby-jacket-cloth",
    "abby-jacket-holster",
    "abby-leg-holster",
    "abby-leg-holster-80s",
    "abby-leg-holster-badlands",
    "abby-leg-holster-tracking",
    "abby-necklace-cloth",
    "abby-nude-body",
    "abby-nude-bra",
    "abby-nude-head",
    "abby-nude-pants",
    "abby-nude-tanktop",
    "abby-owen-backpack",
    "abby-owen-backpack-straps-cloth",
    "abby-pants",
    "abby-pelvis-holster",
    "abby-pilot-eyewear",
    "abby-prisoner-post-corrective-body",
    "abby-prisoner-post-corrective-head",
    "abby-prisoner-post-corrective-tanktop",
    "abby-prisoner-post-corrective-tanktop-raised",
    "abby-prisoner-skel",
    "abby-ratking-gore-body",
    "abby-santa-barbara-body",
    "abby-santa-barbara-holster-body",
    "abby-santa-barbara-prisoner-body",
    "abby-santa-barbara-prisoner-head",
    "abby-santa-barbara-prisoner-tanktop",
    "abby-santa-barbara-prisoner-tanktop-raised",
    "abby-santa-barbara-prisoner-wet-hair",
    "abby-seattle-cafe-body",
    "abby-seattle-cafe-jacket",
    "abby-skel",
    "abby-star-earring-cloth",
    "abby-swim-body",
    "abby-tanktop",
    "abby-tanktop-holster",
    "abby-tracking-body",
    "abby-tracking-braid-cloth",
    "abby-tracking-braid-nocloth",
    "abby-tracking-head-misc",
    "abby-tracking-no-jacket-body",
    "abby-tracking-no-jacket-no-boots-body",
    "abby-tracking-shirt-tail-under-jacket",
    "abby-trailer-050-arm",
    "abby-wet-hair-cloth",
    "abby-wet-hair-cloth-skel",
    "abby-zoo-body",
    "abby-zoo-holster",
    "anim-abby-player-backpack",
    "anim-abby-player-bindpose",
    "anim-abby-player-gestures",
    "anim-abby-player-ladder",
    "anim-abby-player-mm-explore",
    "anim-abby-player-mm-tense",
    "anim-abby-player-rope",
    "anim-dina",
    "anim-dina-facial",
    "anim-ellie-facial-idles",
    "anim-ellie-lose-balance",
    "anim-ellie-player-backpack",
    "anim-ellie-player-balance",
    "anim-ellie-player-bindpose",
    "anim-ellie-player-boat",
    "anim-ellie-player-gestures",
    "anim-ellie-player-hands",
    "anim-ellie-player-horse-backpack",
    "anim-ellie-player-ladder",
    "anim-ellie-player-mm-aim",
    "anim-ellie-player-mm-cover",
    "anim-ellie-player-mm-crouch",
    "anim-ellie-player-mm-explore",
    "anim-ellie-player-mm-melee",
    "anim-ellie-player-mm-tense",
    "anim-ellie-player-mm-tense-shared",
    "anim-ellie-player-mm-uneasy",
    "anim-ellie-player-mm-wade",
    "anim-ellie-player-movement",
    "anim-ellie-player-movement-combat",
    "anim-ellie-player-rope",
    "anim-ellie-player-scavenge",
    "anim-ellie-player-throw",
    "anim-ellie-player-traversal",
    "anim-ellie-player-water-u4",
    "anim-joel",
    "anim-melee-abby-t2",
    "anim-melee-ellie-t2",
    "anim-melee-player-shared-t2",
    "anim-player-gun-abby",
    "anim-player-gun-ellie",
    "anim-player-gun-shared",
    "anim-player-movement-balance",
    "anim-player-movement-push-pull",
    "anim-player-movement-slope-slide",
    "anim-shared-player-gestures",
    "anim-shared-player-scavenge",
    "backpack-abby-80s",
    "backpack-abby-badlands",
    "backpack-abby-bill-western",
    "backpack-abby-joel-uncharted",
    "backpack-abby-santa-barbara",
    "backpack-ellie",
    "backpack-ellie-16",
    "backpack-ellie-astro",
    "backpack-ellie-intergalactic",
    "backpack-rogue-ellie-base",
    "backpack-rogue-ellie-base-marlene",
    "base-female-collision-backpack",
    "base-female-skel",
    "base-female-weapon-strap-collision",
    "base-male-skel",
    "bill-jacket-cloth",
    "bill-player-backpack",
    "bill-player-backpack-straps-cloth",
    "bill-player-bandage-bicep-l",
    "bill-player-bandage-forearm-r",
    "bill-player-head",
    "bill-player-leg-holster",
    "bill-player-legs",
    "bill-player-pelvis-holster",
    "bill-player-skel",
    "bill-player-torso",
    "bill-western-jacket-cloth",
    "bill-western-player-backpack-straps-cloth",
    "bill-western-player-backpack-straps-cloth-skel",
    "bill-western-player-head",
    "dina-backpack",
    "dina-backpack-zip-cloth",
    "dina-body",
    "dina-boots",
    "dina-farm-arms",
    "dina-farm-base-hair",
    "dina-farm-explore-body",
    "dina-farm-hair-strand-cloth",
    "dina-farm-home-body",
    "dina-farm-sleepwear-body",
    "dina-farm-sleepwear-hair",
    "dina-festival-side-strand-cloth",
    "dina-hair",
    "dina-head",
    "dina-player-backpack",
    "dina-player-backpack-gas-can",
    "dina-player-backpack-zip-cloth",
    "dina-player-hair",
    "dina-player-hair-cloth",
    "dina-player-head",
    "dina-player-l-bicep-bandage",
    "dina-player-leg-holster-r",
    "dina-player-no-jacket-body",
    "dina-player-no-jacket-l-bicep-bandage",
    "dina-player-no-jacket-r-forearm-bandage",
    "dina-player-patrol-body",
    "dina-player-patrol-glove",
    "dina-player-patrol-hair",
    "dina-player-patrol-hand",
    "dina-player-patrol-l-bicep-bandage",
    "dina-player-patrol-no-jacket-body",
    "dina-player-patrol-no-jacket-l-bicep-bandage",
    "dina-player-patrol-no-jacket-r-forearm-bandage",
    "dina-player-patrol-r-forearm-bandage",
    "dina-player-r-forearm-bandage",
    "dina-player-seattle-body",
    "dina-player-seattle-jacket-cloth",
    "dina-player-side-strand-cloth",
    "dina-player-skel",
    "dina-player-vest-zipper-cloth",
    "dina-seattle-jacket-cloth",
    "dina-skel",
    "ellie-14-backpack",
    "ellie-14-backpack-straps-cloth",
    "ellie-14-body",
    "ellie-14-epilogue-body",
    "ellie-14-epilogue-jacket-cloth",
    "ellie-14-epilogue-strings-cloth",
    "ellie-14-hair-strands-cloth",
    "ellie-14-head",
    "ellie-14-hero-body",
    "ellie-14-hero-model-viewer-body",
    "ellie-14-hospital-body",
    "ellie-14-hospital-body-pose1",
    "ellie-14-hospital-hair",
    "ellie-14-hospital-head",
    "ellie-14-pin-dangling-cloth",
    "ellie-14-ponytail-cloth",
    "ellie-14-ponytail-nocloth",
    "ellie-14-prologue-body",
    "ellie-14-prologue-laces-cloth",
    "ellie-14-skel",
    "ellie-14-spaceship-pin",
    "ellie-arms",
    "ellie-astro-backpack",
    "ellie-astro-body",
    "ellie-astro-body-no-helmet",
    "ellie-astro-explore-wrap",
    "ellie-astro-hair",
    "ellie-astro-helmet",
    "ellie-astro-l-bicep-bandage",
    "ellie-astro-leg-holster-r",
    "ellie-astro-r-forearm-bandage",
    "ellie-astro-visor",
    "ellie-babycarrier-flap-cloth",
    "ellie-backpack",
    "ellie-backpack-gas-can",
    "ellie-backpack-zip-cloth",
    "ellie-backpack-zip-cloth-skel",
    "ellie-backpack-zip-nocloth",
    "ellie-bandage-bicep-l",
    "ellie-bandage-forearm-r",
    "ellie-beach-fight-body",
    "ellie-beach-fight-head",
    "ellie-body",
    "ellie-bracelet",
    "ellie-epilogue-body",
    "ellie-farm-boar-backpack",
    "ellie-farm-boar-body",
    "ellie-farm-boar-jacket",
    "ellie-farm-boar-jacket-no-backpack",
    "ellie-farm-boar-shirt",
    "ellie-farm-explore-toys",
    "ellie-farm-explore-tshirt",
    "ellie-farm-explore-tshirt-body",
    "ellie-farm-explore-wrap",
    "ellie-farm-hair-cloth",
    "ellie-farm-head",
    "ellie-farm-outro-hair-cloth",
    "ellie-farm-outro-hair-nocloth",
    "ellie-farm-restless-body",
    "ellie-farm-restless-shirt",
    "ellie-farm-restless-shirt-posed",
    "ellie-festival-body",
    "ellie-festival-hair",
    "ellie-festival-jacket-body",
    "ellie-festival-shirts-cloth",
    "ellie-festival-shirts-nocloth",
    "ellie-festival-strand-hair-cloth",
    "ellie-festival-strand-hair-cloth-skel",
    "ellie-festival-strand-hair-nocloth",
    "ellie-fingerless-arms",
    "ellie-grave-body",
    "ellie-hair-cloth",
    "ellie-hair-cloth-skel",
    "ellie-hair-marketing-cloth",
    "ellie-hair-visor-up",
    "ellie-head",
    "ellie-head-astro",
    "ellie-head-visor-up",
    "ellie-intergalactic-arms",
    "ellie-intergalactic-body",
    "ellie-intergalactic-fingerless-arms",
    "ellie-intergalactic-hair",
    "ellie-intergalactic-jacket",
    "ellie-intergalactic-l-bicep-bandage",
    "ellie-intergalactic-r-forearm-bandage",
    "ellie-intergalactic-wrap",
    "ellie-jacket-cloth",
    "ellie-jacket-cloth-skel",
    "ellie-jacket-marketing-cloth",
    "ellie-leg-holster-r",
    "ellie-nude-hair-cloth",
    "ellie-patrol-barefoot",
    "ellie-patrol-boots",
    "ellie-patrol-explore-wrap",
    "ellie-patrol-hair",
    "ellie-patrol-hair-hood-up",
    "ellie-patrol-hands",
    "ellie-patrol-home-hoodie-cloth",
    "ellie-patrol-home-hoodie-string-cloth",
    "ellie-patrol-hoodie",
    "ellie-patrol-hoodie-cloth",
    "ellie-patrol-hoodie-hood-down",
    "ellie-patrol-hoodie-hood-up",
    "ellie-patrol-hoodie-nocloth",
    "ellie-patrol-hoodie-shrink",
    "ellie-patrol-hoodie-string-cloth",
    "ellie-patrol-jacket",
    "ellie-patrol-l-bicep-bandage",
    "ellie-patrol-l-glove",
    "ellie-patrol-l-hand",
    "ellie-patrol-pants",
    "ellie-patrol-r-forearm-bandage",
    "ellie-patrol-r-glove",
    "ellie-patrol-r-hand",
    "ellie-patrol-socks",
    "ellie-returning-home-body",
    "ellie-santa-barbara-arms",
    "ellie-santa-barbara-backpack",
    "ellie-santa-barbara-body",
    "ellie-santa-barbara-body-skin",
    "ellie-santa-barbara-finger-cut",
    "ellie-santa-barbara-finger-cut-body",
    "ellie-santa-barbara-fingerless-arms",
    "ellie-santa-barbara-hair-cloth",
    "ellie-santa-barbara-hair-cloth-skel",
    "ellie-santa-barbara-l-bicep-bandage",
    "ellie-santa-barbara-snared-messy-hair-cloth",
    "ellie-santa-barbara-strand-hair-cloth",
    "ellie-santa-barbara-tanktop",
    "ellie-santa-barbara-tanktop-skin",
    "ellie-santabarbara-explore-wrap",
    "ellie-santabarbara-up-hair-cloth",
    "ellie-savage-starlight-body",
    "ellie-savage-starlight-l-bicep-bandage",
    "ellie-savage-starlight-leg-holster-r",
    "ellie-savage-starlight-r-forearm-bandage",
    "ellie-seattle-body",
    "ellie-seattle-body-skin",
    "ellie-seattle-explore-wrap",
    "ellie-seattle-fingerless-hands",
    "ellie-seattle-hair-hood-up",
    "ellie-seattle-hands",
    "ellie-seattle-hoodie-cloth",
    "ellie-seattle-hoodie-cloth-skel",
    "ellie-seattle-hoodie-nocloth",
    "ellie-seattle-hoodie-string-cloth",
    "ellie-seattle-hoodie-string-skel",
    "ellie-seattle-hoodie-up",
    "ellie-seattle-l-bicep-bandage",
    "ellie-seattle-r-forearm-bandage",
    "ellie-seattle-suture-body",
    "ellie-seattle-suture-jacket-cloth",
    "ellie-seattle-suture-left-arm",
    "ellie-seattle-tshirt",
    "ellie-seattle-tshirt-arms",
    "ellie-seattle-tshirt-legs",
    "ellie-seattle-tshirt-topless-body",
    "ellie-skel",
    "ellie-star-explore-wrap",
    "ellie-strand-hair-cloth",
    "ellie-strand-hair-cloth-skel",
    "ellie-strand-hair-marketing-cloth",
    "ellie-strand-hair-nocloth",
    "ellie-strand-hair-tucked",
    "ellie-swim-arms",
    "ellie-swim-body",
    "ellie-swim-fingerless-arms",
    "ellie-underwear-body",
    "ellie-underwear-pants-body",
    "ellie14-iconic-arms",
    "ellie14-iconic-body",
    "ellie14-iconic-fingerless-arms",
    "ellie14-iconic-l-bicep-bandage",
    "ellie14-iconic-no-sleeve-arms",
    "ellie14-iconic-no-sleeve-fingerless-arms",
    "ellie14-iconic-no-sleeve-l-bicep-bandage",
    "ellie14-iconic-no-sleeve-r-forearm-bandage",
    "ellie14-iconic-r-forearm-bandage",
    "ellie14-iconic-sleeve",
    "ellie16-backpack",
    "ellie16-hair",
    "ellie16-head",
    "ellie16-patrol-body",
    "ellie16-patrol-l-bicep-bandage",
    "ellie16-strand-hair-cloth",
    "ellie16-ultimatum-body",
    "ellie16-ultimatum-hoodie-string-cloth",
    "flashlight-l-armytek",
    "flashlight-l-military-tan",
    "gas-mask-abby",
    "gas-mask-ellie",
    "gas-mask-ellie-young",
    "gas-mask-standard",
    "gore-finisher-abby",
    "gore-finisher-ellie",
    "gore-head-pieces",
    "jesse-backpack-straps-cloth",
    "jesse-body",
    "jesse-hair-cloth",
    "jesse-head",
    "jesse-player-backpack",
    "jesse-player-backpack-straps-cloth",
    "jesse-player-bandage-bicep-l",
    "jesse-player-bandage-forearm-r",
    "jesse-player-bandage-patrol-bicep-l",
    "jesse-player-bandage-patrol-forearm-r",
    "jesse-player-bandage-seattle-bicep-l",
    "jesse-player-bandage-seattle-forearm-r",
    "jesse-player-body",
    "jesse-player-festival-body",
    "jesse-player-gloves",
    "jesse-player-hair-cloth",
    "jesse-player-hands",
    "jesse-player-head",
    "jesse-player-jacket-cloth",
    "jesse-player-leg-holster",
    "jesse-player-patrol-body",
    "jesse-player-patrol-jacket-cloth",
    "jesse-player-pelvis-holster",
    "jesse-player-skel",
    "jesse-seattle-backpack",
    "jesse-seattle-body",
    "jesse-seattle-jacket-backpack-cloth",
    "jesse-seattle-jacket-backpack-nocloth",
    "jesse-skel",
    "joel-backpack",
    "joel-backpack-jacket-cloth",
    "joel-backpack-strap-cloth",
    "joel-body",
    "joel-guitar-player-body",
    "joel-guitar-player-hair",
    "joel-guitar-player-head",
    "joel-guitar-player-legs",
    "joel-guitar-player-skel",
    "joel-hair-cloth",
    "joel-head",
    "joel-pants",
    "joel-player-backpack",
    "joel-player-backpack-jacket-cloth",
    "joel-player-backpack-jacket-cloth-skel",
    "joel-player-bandage-bicep-l",
    "joel-player-bandage-forearm-r",
    "joel-player-bandage-jacket-bicep-l",
    "joel-player-bandage-jacket-forearm-r",
    "joel-player-bandage-t1-hero-bicep-l",
    "joel-player-bandage-t1-hero-forearm-r",
    "joel-player-bandage-t1-hospital-bicep-l",
    "joel-player-bandage-t1-hospital-forearm-r",
    "joel-player-bandage-t1-swim-bicep-l",
    "joel-player-bandage-t1-swim-forearm-r",
    "joel-player-bandage-uncharted-bicep-l",
    "joel-player-bandage-uncharted-forearm-r",
    "joel-player-body",
    "joel-player-hair-cloth",
    "joel-player-head",
    "joel-player-jacket-backpack",
    "joel-player-jacket-holster",
    "joel-player-leg-holster",
    "joel-player-pants",
    "joel-player-skel",
    "joel-player-t1-hair",
    "joel-player-t1-head",
    "joel-player-t1-hero-body",
    "joel-player-t1-hospital-body",
    "joel-player-t1-swim-body",
    "joel-player-tracking-body",
    "joel-player-tracking-pants",
    "joel-player-uncharted-head",
    "joel-player-uncharted-jacket-holster",
    "joel-player-uncharted-leg-holster",
    "joel-player-uncharted-legs",
    "joel-player-uncharted-necklace-cloth",
    "joel-player-uncharted-torso",
    "joel-skel",
    "joel-t1-hair",
    "joel-t1-head",
    "joel-t1-patrol-body",
    "joel-t1-swim-backpack",
    "lev-player-abby-jacket-body",
    "lev-player-abby-jacket-cloth",
    "lev-player-abby-jacket-l-bicep-bandage",
    "lev-player-abby-jacket-r-forearm-bandage",
    "lev-player-backpack",
    "lev-player-backpack-gas-can",
    "lev-player-backpack-zip-cloth",
    "lev-player-body",
    "lev-player-hair",
    "lev-player-hair-santa-barbara",
    "lev-player-head",
    "lev-player-jacket-cloth",
    "lev-player-l-bicep-bandage",
    "lev-player-leg-holster-r",
    "lev-player-r-forearm-bandage",
    "lev-player-santa-barbara-body",
    "lev-player-santa-barbara-l-bicep-bandage",
    "lev-player-santa-barbara-leg-holster-r",
    "lev-player-santa-barbara-r-forearm-bandage",
    "lev-player-skel",
    "lev-player-white-shirt-body",
    "lev-player-white-shirt-l-bicep-bandage",
    "lev-player-white-shirt-leg-holster-r",
    "lev-player-white-shirt-r-forearm-bandage",
    "manny-backpack",
    "manny-backpack-straps-cloth",
    "manny-beard",
    "manny-body",
    "manny-head",
    "manny-player-backpack",
    "manny-player-backpack-straps-cloth",
    "manny-player-bandage-bicep-l",
    "manny-player-bandage-finding-dad-bicep-l",
    "manny-player-bandage-finding-dad-forearm-r",
    "manny-player-bandage-forearm-r",
    "manny-player-bandage-jacket-bicep-l",
    "manny-player-bandage-jacket-forearm-r",
    "manny-player-body",
    "manny-player-finding-dad-body",
    "manny-player-finding-dad-head",
    "manny-player-hair",
    "manny-player-head",
    "manny-player-leg-holster",
    "manny-player-pelvis-holster",
    "manny-player-skel",
    "manny-player-tracking-body",
    "manny-skel",
    "marlene-player-backpack",
    "marlene-player-backpack-gas-can",
    "marlene-player-backpack-zip-cloth",
    "marlene-player-bandage-bicep-l",
    "marlene-player-bandage-forearm-r",
    "marlene-player-hair-cloth",
    "marlene-player-head",
    "marlene-player-leg-holster-r",
    "marlene-player-legs",
    "marlene-player-skel",
    "marlene-player-strand-hair-cloth",
    "marlene-player-torso",
    "mel-backpack-fatconst",
    "mel-body",
    "mel-head",
    "mel-holster",
    "mel-pants",
    "mel-player-aquarium-body",
    "mel-player-aquarium-jacket-cloth",
    "mel-player-aquarium-l-bicep-bandage",
    "mel-player-aquarium-r-forearm-bandage",
    "mel-player-backpack",
    "mel-player-backpack-gas-can",
    "mel-player-backpack-zip-cloth",
    "mel-player-body",
    "mel-player-hair",
    "mel-player-head",
    "mel-player-l-bicep-bandage",
    "mel-player-leg-holster-r",
    "mel-player-r-forearm-bandage",
    "mel-player-seattle-body",
    "mel-player-seattle-l-bicep-bandage",
    "mel-player-seattle-r-forearm-bandage",
    "mel-player-skel",
    "mel-skel",
    "npc-normal-base",
    "proto",
    "rifle-m14-sniper",
    "samuel-base",
    "shotgun-remington-pump-sawedoff",
    "sullivan-base",
    "tommy-backpack",
    "tommy-backpack-string-cloth",
    "tommy-body",
    "tommy-default-hair-cloth",
    "tommy-default-jacket-cloth",
    "tommy-hair",
    "tommy-head",
    "tommy-pants",
    "tommy-patrol-body",
    "tommy-patrol-hair",
    "tommy-patrol-hair-cloth",
    "tommy-patrol-pants",
    "tommy-player-backpack",
    "tommy-player-bandage-bicep-l",
    "tommy-player-bandage-forearm-r",
    "tommy-player-bandage-uncharted-bicep-l",
    "tommy-player-bandage-uncharted-forearm-r",
    "tommy-player-body",
    "tommy-player-default-hair-cloth",
    "tommy-player-default-jacket-cloth",
    "tommy-player-farm-body",
    "tommy-player-farm-head",
    "tommy-player-hair",
    "tommy-player-head",
    "tommy-player-jacket-bandage-bicep-l",
    "tommy-player-jacket-bandage-forearm-r",
    "tommy-player-jacket-holster",
    "tommy-player-leg-holster",
    "tommy-player-pants",
    "tommy-player-patrol-body",
    "tommy-player-patrol-hair",
    "tommy-player-patrol-hair-cloth",
    "tommy-player-patrol-pants",
    "tommy-player-ponytail-hair-cloth",
    "tommy-player-skel",
    "tommy-player-tracking-body",
    "tommy-player-uncharted-body",
    "tommy-player-uncharted-head",
    "tommy-player-uncharted-jacket-cloth",
    "tommy-player-uncharted-jacket-holster",
    "tommy-player-uncharted-leg-holster",
    "tommy-ponytail-hair-cloth",
    "tommy-skel",
    "yara-player-backpack",
    "yara-player-backpack-gas-can",
    "yara-player-backpack-zip-cloth",
    "yara-player-bandage-bicep-l",
    "yara-player-bandage-forearm-r",
    "yara-player-bandage-jacket-bicep-l",
    "yara-player-bandage-jacket-forearm-r",
    "yara-player-body",
    "yara-player-hair",
    "yara-player-head",
    "yara-player-leg-holster-r",
    "yara-player-safehouse-body",
    "yara-player-skel",
    "yara-player-walk-zipped-body",
    "young-abby",
    "young-abby-backpack",
    "young-abby-backpack-strap-cloth",
    "young-abby-braid-cloth",
    "young-abby-head",
    "young-abby-leg-holster",
    "young-abby-skel",
    "young-abby-swim",
};
struct AppearanceAssetPlan { std::uint64_t look; std::uint16_t count; std::array<std::uint16_t,128> packages; };
inline constexpr AppearanceAssetPlan AppearanceAssetPlans[] = {
    {0x0002ac1221e074b5ull,46,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,583,589,593,594,595,596,597,598,599,604,605,606}}, // tommy-player-tracking
    {0x00d34d30115cf476ull,42,{19,23,27,30,69,74,77,80,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-tracking-no-backpack
    {0x00d3ac9d537c3648ull,43,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,442,449,450,461,462,464,465,466,467,478}}, // joel-player-t1-hero
    {0x00d698145c580c38ull,44,{8,9,10,11,13,16,35,41,69,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-badlands-no-backpack
    {0x013e9aa791c01074ull,45,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,140,142,147,227,228,231,232,233,234,235,236,279,281,282,362,478}}, // ellie-astro
    {0x02af949e57521f17ull,39,{19,23,25,30,69,82,84,85,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-zoo-no-backpack
    {0x02b5ede481d7ee18ull,46,{0,3,14,17,19,23,30,39,51,69,73,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-holster-no-backpack
    {0x0462ded3e8d2ed7eull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,244,362,385,386,387,388,389,478}}, // ellie-16-patrol-no-backpack
    {0x052bd43057bdf9a3ull,47,{7,19,26,30,33,34,35,69,74,75,76,77,80,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-tracking-no-holster
    {0x081d4519177948f1ull,16,{137,142,144,147,204,362,478,542,543,544,545,546,564,565,568,569}}, // mel
    {0x082404ee7bef1ac2ull,40,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,280,295,358,359,360,362,364,368,478}}, // ellie-seattle-tshirt
    {0x089d664ff5b68e00ull,4,{137,142,240,241}}, // ellie-backpack-zip-cloth
    {0x0a4b9aee9b3b10fbull,44,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,447,448,458,459,460,461,462,464,470,471,478}}, // joel-player-tracking
    {0x0bd8cc9e57a8300aull,45,{8,9,10,11,12,13,16,35,41,69,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-badlands-holster-no-backpack
    {0x0c810c77b52be3c9ull,4,{137,142,259,329}}, // ellie-farm-hair-cloth
    {0x0def7e241692139dull,12,{121,137,142,147,266,267,269,270,271,273,280,362}}, // ellie-festival
    {0x0f5462467c6c259eull,44,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,276,280,294,341,347,350,352,353,354,362,364,368,478}}, // ellie-seattle-no-backpack
    {0x139e65016bbfaeedull,37,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,251,253,259,260,362,478}}, // ellie-farm-boar-no-backpack
    {0x1477d6e95c7b6190ull,41,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,139,142,147,205,206,207,211,212,219,224,362,478}}, // ellie-14-swim-model-viewer
    {0x15bc5d8ef7564f94ull,4,{82,83,137,142}}, // abby-80s-wet-hair-cloth
    {0x166e5adb362bcbd2ull,44,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,240,244,260,294,322,325,326,328,330,332,333,362,478}}, // ellie-santabarbara-finger-cut
    {0x1b3fdb9ebbfed8adull,4,{137,142,350,351}}, // ellie-seattle-hoodie-string-cloth
    {0x1b8811323cbfdd13ull,52,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,239,240,280,294,342,344,345,346,347,349,350,352,353,354,362,364,368,395,399,478}}, // ellie-seattle-skin
    {0x1e93dffb8d7ebe29ull,36,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,385,386,389,478}}, // ellie-16-swim
    {0x1fa38a229a026f90ull,44,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,583,586,587,589,605,607,608,609,610,611}}, // tommy-player-uncharted
    {0x1ff3fdf814f994beull,21,{137,142,144,145,146,147,177,178,179,180,181,182,184,185,186,187,201,362,392,565,568}}, // dina-player-no-jacket
    {0x22d5f863c292ec79ull,4,{137,142,364,365}}, // ellie-strand-hair-cloth
    {0x23dd0b9d4d35da70ull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,385,386,389,390,391,478}}, // ellie-16-ultimatum-no-backpack
    {0x2448d8d4d8edc4d1ull,4,{137,142,272,332}}, // ellie-santa-barbara-strand-hair-cloth
    {0x2535ff9781647985ull,47,{6,7,8,9,10,11,13,16,35,41,69,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,134,137,142,147,362,398,478}}, // abby-badlands
    {0x276b19672ba69d46ull,43,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,512,513,518,519,523,524,525,526,527,528}}, // manny-player-tracking
    {0x284d7e7f83946c11ull,4,{21,22,137,142}}, // abby-braid-cloth
    {0x290d14f9492ea412ull,48,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,237,255,258,280,294,362,364,368,374,375,376,377,382,383,395,399,478}}, // ellie-iconic14-alt-no-backpack
    {0x2b1759dcfc7e8068ull,38,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,631,632,633,634,635}}, // abby-young-swim-no-backpack
    {0x2de030feea4b4d17ull,40,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,276,280,341,347,350,362,364,368,478}}, // ellie-talk
    {0x2e9849ef9e47b0caull,21,{137,142,144,145,146,147,362,392,487,488,489,490,491,493,494,495,496,497,502,565,568}}, // lev-player
    {0x31424592003b6ae0ull,56,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,142,147,237,271,273,280,283,284,285,286,287,288,289,290,294,362,399,478}}, // ellie-intergalactic-no-backpack
    {0x318c4fdd168a3c9aull,20,{137,142,144,145,146,147,178,180,181,183,197,198,199,201,238,240,362,392,565,568}}, // dina-player-test
    {0x31f0b43401f0bce4ull,43,{19,23,30,38,69,74,75,77,80,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-tracking-holster-no-backpack
    {0x31fd8eb076b5876bull,39,{19,23,30,69,79,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-tracking-no-jacket-no-boots-no-backpack
    {0x38b7721ed020595bull,46,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,395,399,478,547,548,549,550,551,552,553,555,556,558,563}}, // mel-player-aquarium
    {0x38d0ce9f2b6359ecull,44,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,405,406,407,408,414,416,417,418,420,423,424,478}}, // jesse-player-festival
    {0x3b667fb825b76c2eull,44,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,144,145,146,147,362,392,434,435,436,437,438,478,565,568}}, // joel-guitar-player
    {0x3bf5c69fcbef9b8eull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,207,211,212,220,224,362,478}}, // ellie-14-swim-no-backpack
    {0x3e8a915a7b57a61aull,24,{114,115,119,122,123,128,137,142,145,146,147,166,167,168,170,171,174,176,204,362,392,478,565,568}}, // dina-farm-home
    {0x40374fcff5721b81ull,45,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,405,406,411,412,413,416,417,418,419,420,423,424,478}}, // jesse-player
    {0x41b5f0de294208bfull,12,{121,137,142,145,147,430,431,433,439,440,441,478}}, // joel
    {0x423d16444ee9f87aull,41,{6,7,19,23,30,69,79,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-tracking-no-jacket-no-boots
    {0x431441b4fe9a8c4full,42,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,246,260,272,323,328,329,331,332,333,362,478}}, // ellie-santabarbara-no-backpack-model-viewer
    {0x4410154316145603ull,51,{1,2,6,7,15,18,19,20,24,31,37,40,43,69,70,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,133,137,142,147,362,398,478}}, // abby-80s
    {0x45837442a4fb9bc0ull,51,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,239,240,280,294,341,345,347,349,350,351,352,353,354,362,364,368,395,399,478}}, // ellie-seattle-model-viewer
    {0x46011fe464075da5ull,23,{137,142,143,144,145,146,147,362,392,530,531,532,533,534,535,536,537,538,539,540,541,565,568}}, // marlene-player
    {0x47a8910e6ce8f4baull,46,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,583,584,585,594,597,598,600,601,602,603,604,605}}, // tommy-player-patrol
    {0x47c75d44cb6874d9ull,29,{0,3,14,17,19,23,30,39,51,69,82,86,87,88,89,90,91,92,122,125,127,128,130,131,137,142,147,398,478}}, // abby-alt
    {0x483385cd0bdc747bull,43,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,240,244,260,294,322,323,328,330,332,333,362,478}}, // ellie-santabarbara
    {0x48dd2ca7d9a36c57ull,48,{7,19,30,33,34,35,38,39,69,74,75,76,77,80,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-tracking
    {0x492d70e1c4205e32ull,46,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,405,406,409,410,415,416,417,418,420,421,422,423,424,478}}, // jesse-player-patrol
    {0x49398b9122354843ull,38,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,628,631,632,633,634}}, // abby-young-no-backpack
    {0x4b5d1b0b68bb77a7ull,44,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,205,206,208,209,210,211,212,219,220,221,224,362,478}}, // ellie-14-epilogue
    {0x4b7f8f19b27e0332ull,27,{19,23,30,32,34,35,42,69,82,86,87,88,89,90,91,92,122,125,127,128,130,131,137,142,147,398,478}}, // abby-jacket-alt
    {0x4c8d2eb92dd0e41cull,41,{14,17,19,23,30,39,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-santabarbara-alt-skin
    {0x4ce6c49a7598e101ull,40,{14,17,19,30,60,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-santabarbara-no-backpack
    {0x4d492b41e0391591ull,40,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,244,260,294,323,330,333,336,362,478}}, // ellie-santabarbara-snared
    {0x4e470344668c6cf8ull,43,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,240,244,260,294,322,323,328,330,332,333,362,478}}, // ellie-santabarbara-free
    {0x521505f6db341002ull,4,{137,142,291,292}}, // ellie-jacket-cloth
    {0x5228ebfeff4fc8cdull,4,{137,142,311,362}}, // ellie-test
    {0x52dff572a0df3f3dull,53,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,142,147,280,294,344,345,346,353,354,362,364,368,399,478}}, // ellie-seattle-alt
    {0x550cdebfe56c8265ull,49,{0,3,6,7,14,17,19,21,23,30,39,51,69,73,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-holster
    {0x57e7ad8e62d36813ull,22,{137,142,144,145,146,147,177,178,179,180,181,182,183,184,197,198,199,201,362,392,565,568}}, // dina-player
    {0x58a732758fd53ac0ull,45,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,583,584,585,589,591,592,593,597,598,604,605}}, // tommy-player-farm
    {0x58c9d7c0afa99fbfull,20,{137,142,144,145,146,147,362,392,487,488,489,491,493,502,503,504,505,506,565,568}}, // lev-player-white-shirt
    {0x5990e5ba8361ab55ull,39,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,629,630,632,633,634,635}}, // abby-young-swim
    {0x5a6c8a3300e9a9e1ull,45,{14,17,19,23,30,52,69,71,82,85,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-swim-holster-no-backpack
    {0x5ac2bca6be9fe044ull,42,{7,19,23,30,33,67,68,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-seattle-cafe
    {0x5b54995cc81d4b83ull,43,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,229,230,231,233,234,235,237,255,281,362,364,478}}, // ellie-astro-no-helmet-no-backpack
    {0x5c4b3556a5e7687aull,46,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,136,137,142,147,362,442,455,456,464,465,472,473,474,475,476,477,478}}, // joel-player-uncharted
    {0x5c8548f2ea564a5bull,40,{54,55,56,57,58,62,63,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-santabarbara-prisoner-post-corrective
    {0x5d181f4446408756ull,46,{6,7,14,17,19,23,30,69,82,84,85,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-zoo
    {0x5f157128a0322a35ull,40,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,244,260,323,328,330,332,333,362,478}}, // ellie-santabarbara-free-no-backpack
    {0x5fae0fb74825dc76ull,43,{0,3,4,5,19,23,30,51,69,72,81,82,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-keyart
    {0x600998cb093eac2dull,4,{20,22,137,142}}, // abby-braid-80s-cloth
    {0x60acecc9bb5cc9a8ull,4,{137,142,443,444}}, // joel-player-backpack-jacket-cloth
    {0x610fec9c4759367aull,44,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,244,245,246,260,294,323,328,330,331,332,333,362,478}}, // ellie-santabarbara-no-backpack
    {0x62efcabc39297f4cull,45,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,237,255,280,337,338,339,340,362,363,364,368,395,399,478}}, // ellie-savage-starlight-no-backpack
    {0x65e39cbae8a2bd26ull,36,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,385,386,389,478}}, // ellie-16-hospital-no-backpack
    {0x663f85d7013abeedull,47,{7,19,21,23,30,33,34,35,38,69,74,80,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-tracking-no-hat
    {0x66bfa11ab9df3a09ull,47,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,583,588,589,590,593,594,595,596,597,598,599,604,605}}, // tommy-player
    {0x684a3081a402c9f2ull,53,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,111,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,132,137,142,147,226,238,240,243,244,247,248,276,280,291,294,362,364,367,368,399,400,478}}, // ellie-gore
    {0x68a262c94316a7e2ull,47,{1,2,15,18,19,24,31,37,40,43,69,70,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-80s-no-backpack
    {0x69c64d8a3b2f46c3ull,36,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,260,320,332,362,478}}, // ellie-returning-home
    {0x69e0d703666822e3ull,39,{19,23,30,69,78,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-tracking-no-jacket-no-backpack
    {0x6d18ea2a3dbd770full,42,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,139,142,147,205,206,207,211,212,219,224,225,362,478}}, // ellie-14-swim
    {0x6e7292d53b68043aull,55,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,142,147,226,243,244,248,274,276,280,294,362,364,367,368,399,478}}, // ellie-alt-skin
    {0x70ce6c429657b283ull,4,{137,142,291,292}}, // ellie-plaid-jacket-cloth
    {0x712c65c6c3e102bfull,50,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,239,240,280,294,341,345,347,349,350,352,353,354,362,364,368,395,399,478}}, // ellie-seattle
    {0x72f9c618dc465522ull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,267,280,362,364,367,372,478}}, // ellie-growhouse
    {0x73cd18a868ad9f00ull,4,{137,142,276,277}}, // ellie-hair-cloth
    {0x7431e2dd8d5e27b1ull,46,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,228,230,231,232,233,234,235,236,237,255,279,281,282,362,478}}, // ellie-astro-no-backpack
    {0x75dbb2fe9cc07dfeull,43,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,442,451,452,461,462,464,465,466,468,478}}, // joel-player-t1-hospital
    {0x77e9b590b1cf2de3ull,17,{121,137,142,147,226,237,243,244,247,276,280,291,294,343,362,364,368}}, // ellie-no-backpack
    {0x789d307a65084ea4ull,5,{137,142,147,247,362}}, // ellie-listen-mode-standin
    {0x7a510b64a3599392ull,52,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,237,255,280,294,342,343,344,345,346,347,349,350,352,353,354,362,364,368,395,399,478}}, // ellie-seattle-skin-no-backpack
    {0x7aba1a63ba806d7dull,46,{69,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,135,137,142,147,149,151,152,154,155,156,157,158,159,160,162,362,478}}, // bill-player-western
    {0x7ae5b149cf55d330ull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,250,251,252,259,260,332,362,478}}, // ellie-farm-boar
    {0x7bc93f19b49ad272ull,45,{69,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,148,149,150,151,152,153,154,155,156,157,158,362,478}}, // bill-player
    {0x7c1bea0e9e820858ull,46,{7,19,23,26,29,30,33,34,35,36,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-jacket
    {0x7e1bfec0f508ce95ull,53,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,240,280,296,297,299,302,303,304,307,311,312,313,314,315,316,317,318,319,362,364,478}}, // ellie-patrol-home
    {0x7e547e707ce9bdd4ull,4,{137,142,347,348}}, // ellie-seattle-hoodie-yellow-cloth
    {0x7f3cea2a05665338ull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,240,248,249,260,332,362,478}}, // ellie-epilogue-no-backpack
    {0x81df1d0a88c9f3e0ull,45,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,395,399,478,551,552,553,555,556,558,560,561,562,563}}, // mel-player-seattle
    {0x849f10028cf60d9full,44,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,138,142,147,240,242,244,362,384,385,386,387,388,389,396,478}}, // ellie-16-patrol
    {0x85125ee359984b74ull,37,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,251,254,259,260,362,478}}, // ellie-farm-boar-no-backpack-no-jacket
    {0x8616003050703a87ull,37,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,124,126,127,128,130,137,142,147,278,293,362,366,478}}, // ellie-marketing
    {0x86be255a91b57160ull,22,{137,142,144,145,146,147,177,178,179,182,184,188,189,190,192,196,200,201,362,392,565,568}}, // dina-player-patrol
    {0x89085211bf245603ull,43,{54,55,56,57,58,62,63,64,65,66,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-santabarbara-prisoner
    {0x89dbd82acb4dff0dull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,280,295,361,362,364,368,478}}, // ellie-seattle-tshirt-topless
    {0x8a6df6c600802a4cull,36,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,385,386,389,478}}, // ellie-16-swim-no-backpack
    {0x8eaf9ccb61feff48ull,4,{137,142,328,329}}, // ellie-santa-barbara-hair-cloth
    {0x8fa93e899b03a8deull,13,{121,137,142,144,145,147,397,432,478,479,480,481,482}}, // joel-t1-patrol
    {0x91eb37e4608cfc8cull,4,{137,142,150,161}}, // bill-player-backpack-straps-cloth
    {0x92117320f7ff145eull,41,{19,23,28,29,30,36,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-jacket-sleeves-up
    {0x9235792da3cfe7b2ull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,211,212,216,220,224,362,478}}, // ellie-14-hospital-model-viewer
    {0x95f466fc21e512f5ull,27,{19,23,30,32,34,35,42,53,69,86,87,88,89,90,91,92,122,125,127,128,130,131,137,142,147,398,478}}, // abby-tracking-alt
    {0x966f8d7ff4ad7f94ull,43,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,442,453,454,461,462,464,465,466,469,478}}, // joel-player-t1-swim
    {0x96f5a28cabe4ecb9ull,37,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,215,217,218,224,362,478}}, // ellie-14-hospital-lying
    {0x973b10e1bc98ab63ull,59,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,142,147,238,239,240,243,244,248,276,280,294,362,364,367,368,369,370,371,399,478}}, // ellie-swim-alt
    {0x9871d29f137ac7b4ull,40,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,205,206,211,212,214,219,224,362,478}}, // ellie-14-hero-model-viewer
    {0x98f576dbe7c214cdull,20,{137,142,144,145,146,147,362,392,565,568,614,615,616,619,620,622,623,624,626,627}}, // yara-player-walk-zipped
    {0x98ff67680bfda43full,44,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,248,280,294,362,364,368,378,379,380,381,395,399,478}}, // ellie-iconic14-alt-skin
    {0x9aec35ea259d48a4ull,44,{14,17,19,23,30,39,49,50,60,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-santabarbara
    {0x9ca0d319a41bef69ull,45,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,395,399,478,551,552,553,554,555,556,557,558,559,563}}, // mel-player
    {0x9d62eb52adf5715full,45,{7,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,443,445,446,457,458,459,460,461,462,463,464,478}}, // joel-player
    {0x9db42bc88645a43eull,4,{137,142,329,331}}, // ellie-santa-barbara-snared-messy-hair-cloth
    {0x9e5b810a88419fa7ull,40,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,139,142,147,205,207,211,212,220,224,362,478}}, // ellie-14-swim-no-pin
    {0xa0b8366e48e3d642ull,20,{137,142,144,145,146,147,362,392,487,488,489,492,493,498,499,500,501,502,565,568}}, // lev-player-santa-barbara
    {0xa11085ebd2bdb07full,39,{19,23,25,30,69,71,82,85,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-swim-no-backpack
    {0xa169c4a54f94dde4ull,42,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,512,513,515,516,521,522,525,526,527}}, // manny-player-finding-dad
    {0xa2431dbf013769a5ull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,211,212,215,216,220,224,362,478}}, // ellie-14-hospital
    {0xa298e64d99cec504ull,47,{6,7,14,17,19,23,30,52,69,71,82,85,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-swim-holster
    {0xa5a5d2f38b9adf5full,4,{137,142,347,348}}, // ellie-seattle-hoodie-cloth
    {0xa805301fc1a101eaull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,267,271,275,280,362,367,478}}, // ellie-grave
    {0xabc03a80a4b1bfd2ull,45,{0,3,4,5,19,23,25,30,39,51,69,72,81,82,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-no-backpack
    {0xb0668d8c2ad02cfaull,20,{137,142,144,145,146,147,362,392,565,568,614,615,616,617,618,622,623,624,625,626}}, // yara-player-safehouse
    {0xb121432a83304d67ull,37,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,362,384,385,386,389,478}}, // ellie-16-hospital
    {0xb24049aeb2888ba3ull,56,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,239,240,280,294,296,297,299,300,305,306,307,310,311,312,313,314,315,316,317,318,362,364,399,478}}, // ellie-patrol
    {0xb29969cd0dc79e04ull,4,{82,83,137,142}}, // abby-wet-hair-cloth
    {0xb36a8daa4b265715ull,41,{19,23,27,29,30,36,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-jacket-no-backpack
    {0xb39593aaab7b0674ull,43,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,512,513,514,517,520,523,524,525,526,527}}, // manny-player
    {0xb472d357893c3db0ull,4,{137,142,240,241}}, // ellie-backpack-huntergreen-zip-cloth
    {0xb5068c8bc453299aull,56,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,240,280,296,297,299,302,303,304,305,307,308,310,311,312,313,314,315,316,317,318,319,362,364,478}}, // ellie-jackson-home
    {0xb64db4b68658f085ull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,240,248,249,260,332,362,478}}, // ellie-epilogue
    {0xb9b23109b7a903c2ull,59,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,142,147,237,243,244,248,255,276,280,294,335,362,364,367,368,369,370,371,399,478}}, // ellie-swim-alt-no-backpack
    {0xbc33218e3f7878cfull,42,{14,17,19,30,39,52,61,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-santabarbara-holster-no-backpack
    {0xbe2b3c800dc1431dull,41,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,138,142,147,240,322,362,385,386,389,390,391,478}}, // ellie-16-ultimatum
    {0xbe801db5015c1e09ull,12,{137,142,145,147,402,403,404,429,565,566,568,570}}, // jesse
    {0xc2ed12e5e56dd799ull,42,{14,17,19,23,30,52,69,82,84,85,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,398,478}}, // abby-zoo-holster-no-backpack
    {0xc50ca36f611a8dcbull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,259,260,263,264,265,332,362,478}}, // ellie-farm-restless
    {0xc5ff2456ab057294ull,42,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,248,276,280,355,356,357,362,364,367,368,478}}, // ellie-seattle-suture
    {0xc6c5e15399833e37ull,40,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,628,629,630,631,632,633,634}}, // abby-flashback-dad
    {0xc7b0f9ad15cf8832ull,59,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,142,147,226,238,240,243,244,247,248,274,276,280,291,294,362,364,367,368,399,478}}, // ellie
    {0xc7d832cb3aa19005ull,23,{137,142,144,145,146,147,177,178,179,182,184,190,191,193,194,195,200,201,202,362,392,565,568}}, // dina-player-patrol-no-jacket
    {0xc7dc5b97343c72a8ull,24,{114,115,119,122,123,128,137,142,145,146,147,166,167,168,169,170,174,176,204,362,392,478,565,568}}, // dina-farm-explore
    {0xc88ca4842af3ed52ull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,211,212,220,222,223,224,362,478}}, // ellie-14-prologue
    {0xc9630b0c2d0bd923ull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,205,211,212,213,219,224,362,478}}, // ellie-14-hero
    {0xc977f2abd4780702ull,50,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,237,255,280,294,297,298,299,305,311,312,313,314,315,316,317,318,362,364,478}}, // ellie-patrol-no-backpack
    {0xc9e19167573aee93ull,21,{93,94,137,142,144,145,146,147,163,164,165,166,174,175,176,203,204,362,392,565,568}}, // dina
    {0xca258a0c9640582bull,48,{6,7,8,9,10,11,12,13,16,35,41,69,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,134,137,142,147,362,398,478}}, // abby-badlands-holster
    {0xca459ae37eea8435ull,51,{1,2,6,7,15,18,19,20,24,31,37,40,43,52,69,70,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-80s-holster
    {0xcb1b3cbce4a1a5eeull,45,{6,7,14,17,19,23,30,39,52,61,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-santabarbara-holster
    {0xce07144bfe4c2b7eull,46,{6,7,14,17,19,23,30,69,71,82,85,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-swim
    {0xd12c07af4beb45f7ull,46,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,239,240,244,260,294,321,322,324,327,328,330,332,334,362,478}}, // ellie-santabarbara-skin
    {0xd250d6a58bde8112ull,39,{87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478,628,629,630,632,633,634}}, // abby-young
    {0xd2916f2638b21593ull,48,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,238,239,240,280,294,362,364,368,374,375,376,377,382,383,395,399,478}}, // ellie-iconic14-alt
    {0xd2ac3426dc9e7d66ull,4,{137,142,271,272}}, // ellie-festival-strand-hair-cloth
    {0xd4800db23c84c8b8ull,21,{137,142,144,145,146,147,362,392,483,484,485,486,487,488,489,491,493,502,505,565,568}}, // lev-player-abby-jacket
    {0xd60eb2617962a329ull,45,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,239,240,280,322,337,338,339,340,362,364,368,395,399,478}}, // ellie-savage-starlight
    {0xd8eeef1eaf258edbull,44,{19,23,29,30,34,35,36,38,42,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-jacket-holster-no-backpack
    {0xd990f178fe797a00ull,17,{137,142,144,145,147,401,403,404,425,426,427,428,429,565,566,568,570}}, // jesse-seattle
    {0xdb7789b54c550c12ull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,248,249,260,272,329,332,362,478}}, // ellie-epilogue-model-viewer
    {0xde882517bc9f559full,22,{114,115,119,122,123,128,137,142,145,146,147,170,172,173,174,176,204,362,392,478,565,568}}, // dina-farm-sleepwear
    {0xdf0f82fb200d8517ull,48,{7,19,21,23,29,30,33,34,35,39,59,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,394,398,478}}, // abby-jacket-holster-ratking
    {0xdf476fa56758c349ull,62,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,142,147,280,294,296,297,299,300,305,306,307,310,312,313,314,315,316,317,318,362,364,399,478}}, // ellie-patrol-alt
    {0xe03a03db1a688c6eull,45,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,280,297,299,301,302,303,304,306,307,309,315,362,364,478}}, // ellie-patrol-no-jacket
    {0xe0455f43ee630252ull,42,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,140,142,147,227,229,231,233,234,235,281,362,364,478}}, // ellie-astro-no-helmet
    {0xe34a81dbceb53fbcull,47,{6,7,14,17,19,23,30,52,69,82,84,85,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-zoo-holster
    {0xe4fca86934cba30eull,4,{137,142,350,351}}, // ellie-seattle-hoodie-string-yellow-cloth
    {0xe627b7b2ef076e21ull,41,{19,21,23,30,67,68,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-seattle-cafe-no-backpack
    {0xe707bbd22cae9d52ull,10,{121,137,142,147,267,268,280,362,364,367}}, // ellie-festival-jacket
    {0xe7083953f62cad96ull,46,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,237,244,255,260,294,321,324,327,328,330,332,334,335,362,478}}, // ellie-santabarbara-skin-no-backpack
    {0xe8e3c04c27549048ull,48,{1,2,15,18,19,24,31,37,40,43,52,69,70,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby-80s-holster-no-backpack
    {0xe9634f3f200e2946ull,37,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,124,126,127,128,130,137,142,147,278,293,362,366,478}}, // ellie-marketing-no-backpack
    {0xea1ff0138ed24a03ull,4,{137,142,261,329}}, // ellie-farm-outro-hair-cloth
    {0xea6b251b2534cdabull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,255,256,257,259,260,332,362,478}}, // ellie-farm-explore
    {0xea7cf095256bb0c2ull,15,{137,142,144,145,147,565,571,572,577,579,580,581,582,612,613}}, // tommy-patrol
    {0xecc9ee5707336528ull,20,{137,142,144,145,146,147,362,392,565,568,614,615,616,619,620,621,622,623,624,626}}, // yara-player
    {0xed07874d9c0af479ull,38,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,267,280,362,364,367,373,478}}, // ellie-growhouse-pants
    {0xed6d013b52850d32ull,42,{6,7,19,21,23,30,69,78,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-tracking-no-jacket
    {0xeeca4a834f870563ull,39,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,251,252,260,261,262,332,362,478}}, // ellie-farm-outro
    {0xf1493b43389ba681ull,52,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,142,147,244,260,294,321,327,328,330,332,362,399,478}}, // ellie-santabarbara-alt
    {0xf275e6aaadc199c8ull,42,{19,23,44,45,46,47,48,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,478}}, // abby-nude
    {0xf3a4ca7d33fbb191ull,16,{137,142,145,147,565,567,571,572,573,574,575,576,577,578,612,613}}, // tommy
    {0xf5b62291cabe518aull,48,{7,19,23,29,30,33,34,35,36,38,42,69,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,137,142,147,362,394,398,478}}, // abby-jacket-holster
    {0xf7c2ad27c52c7f76ull,41,{91,96,97,98,99,100,101,103,104,105,106,107,108,109,110,114,115,116,117,118,119,120,122,123,126,127,128,130,137,142,147,237,255,256,257,258,259,260,332,362,478}}, // ellie-farm-explore-wrap
    {0xf9103ce5c664cdedull,58,{91,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,122,123,124,126,127,128,129,130,131,132,137,138,141,142,147,238,240,271,273,280,283,284,285,286,287,288,289,294,362,399,478}}, // ellie-intergalactic
    {0xf938caa51d024f5eull,13,{137,142,144,145,147,393,507,508,509,510,511,529,565}}, // manny
    {0xfc149e83ee04ed53ull,48,{0,3,6,14,17,19,21,23,30,51,69,72,82,87,90,91,96,97,98,99,100,101,104,105,106,108,109,110,114,115,116,117,118,119,120,122,123,125,127,128,130,131,137,142,147,362,398,478}}, // abby
};
inline const AppearanceAssetPlan* FindAppearanceAssets(std::uint64_t look) {
    for(const auto& plan:AppearanceAssetPlans) if(plan.look==look) return &plan;
    return nullptr;
}
}
