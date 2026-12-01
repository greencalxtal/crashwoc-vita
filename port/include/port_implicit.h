/* PC build with clang (zig cc): these functions are called before their
 * definition in the same unit. GCC (-fpermissive) takes the implicit
 * declaration and the later definition; clang refuses the redefinition. An
 * unprototyped declaration keeps the same call (default promotions) and
 * matches the definition. Only for main.c, vehicle.c and nuvport.c. */
void NuRndrEndScene();
void ResetChases();
void ResetMaskFeathers();
void NuVpSetClippingMtx();
void ProcessCrashteroidsIntro();
void CheckGliderCollisions();
void GliderBombsHitThings();
void GliderBulletsHitThings();
void DeadGliderCoco();
void DeadGliderWB();
void ExplodeGlider();
void GliderSmoke();
void ControlGlider();
void ControlGliderWeatherBoss();
void GliderFire();
