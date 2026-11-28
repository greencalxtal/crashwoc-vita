/* CWOC_DRAWHASH (gx_rec.inc): the game state logged every 30 frames, to
 * compare two builds or variants: Crash's position and the two random seeds
 * (qrand in game.c, NuRandFloat in nurand.c). */
extern s32 qseed;
extern u32 fseed;

void port_game_state(float pos[3], u32 *qs, u32 *fs) {
    if (player != NULL) {
        pos[0] = player->obj.pos.x;
        pos[1] = player->obj.pos.y;
        pos[2] = player->obj.pos.z;
    } else {
        pos[0] = pos[1] = pos[2] = 0.0f;
    }
    *qs = (u32)qseed;
    *fs = fseed;
}
