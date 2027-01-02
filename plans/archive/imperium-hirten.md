# Imperium: herders, wool and more herds

Requested by the user 2027-01-02 ("wie Fische im Wasser, kann man die Schafe behirten ... Wolle und Fleisch ...
auch noch andere Tiere"); the details were delegated.

## Design
- **Herder's hut** (`BUILDING_HERDERS_HUT`, 2x2, 60 Dn, 8 workers): sends out one herder (`figuretype/herder.c`). The
  herder walks to a herd, looks after a few animals and returns with the goods; a cart pusher delivers them. No animal
  dies, a tended herd grows back to its full size. At most three herders work a herd at the same time.
- **Goods per trip**: sheep wool, wool, meat in turn (1 load); cattle 2 loads of meat (longer trip); deer, wild boar
  and zebra 1 load of meat. About 80 a month with a herd at medium distance. Sheep count as half as far away, because
  herds wander and a wool town would otherwise keep changing to cattle.
- **Wool nobody stores** never blocks the hut: the cart pusher tries the meat, and the herder brings meat instead.
- **Wool** (`RESOURCE_WOOL`) is the last good in the list, so the numbers of the old goods stay. It is a pure trade
  good: cities that buy pottery or furniture buy 25 a year, the realm's own cities buy it too. Forest and desert
  cannot make wool.
- **Herds by terrain**: `TERRAIN_HERDS` in `figuretype/animal.c`. Goats are missing because the repo has no complete
  art for them.
- **Old saves**: save version 0xc5, resource version 6. Goods, ledger, production rates and building records are
  remapped; the city gets the herds of its terrain, wool and wool buyers once.

## Possible next step
A weaver's workshop that turns wool into cloth.
