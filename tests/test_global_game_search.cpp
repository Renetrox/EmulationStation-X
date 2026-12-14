#include "../es-app/src/GlobalGameSearch.h"
#include <cassert>
int main()
{
    using GlobalGameSearch::score;
    assert(score("Mario", "mario.zip", " MARIO ") == 0);
    assert(score("Mario Kart 64", "mk64.z64", "mario") == 1);
    assert(score("Super Mario World", "smw.sfc", "mario") == 2);
    assert(score("Mario Kart 64", "mk64.z64", "64 kart") == 3);
    assert(score("The Legend of Zelda", "zelda64.z64", "zelda64") == 4);
    assert(score("Tekken", "tekken.zip", "mario") == -1);
    assert(score("Tekken", "tekken.zip", " \t") == -1);
    assert(score("Castlevania", "castlevania.zip", "castle mario") == -1);
    assert(score("Pokémon", "pokemon.zip", "pokemon") == 4);
}
