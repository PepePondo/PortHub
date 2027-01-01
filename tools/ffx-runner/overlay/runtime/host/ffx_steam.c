/* The host has no Steamworks client. Entitlement is checked separately by the
 * Android launcher. Never invent a user, initialize a pretend client, or
 * translate a store entitlement into a live Steamworks session. If the game
 * requires that service, its own failure path must remain intact. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "win32hle.h"

/* The panel polls this function. No automatic achievement reporting. */
int ffx_ach_new(int k, char *out, size_t cap) {
    (void)k;
    (void)out;
    (void)cap;
    return 0;
}

/* All nine imports are cdecl. No restart was requested, no callback was
 * registered and no client interface is available. */
static void unavailable(void) { RET(0, 0); }

/* Only report missing services. No user data, identifiers or ticket contents. */
static void init_unavailable(void) {
    fprintf(stderr, "[steam] SteamAPI_Init requested. No Steamworks client available. Returning failure.\n");
    RET(0, 0);
}
static void user_unavailable(void) {
    fprintf(stderr, "[steam] SteamUser requested. No client interface available.\n");
    RET(0, 0);
}

static const win32hle_shim imports[] = {
    { "SteamAPI_Init", init_unavailable },
    { "SteamAPI_RestartAppIfNecessary", unavailable },
    { "SteamAPI_Shutdown", unavailable },
    { "SteamAPI_RunCallbacks", unavailable },
    { "SteamAPI_RegisterCallback", unavailable },
    { "SteamAPI_UnregisterCallback", unavailable },
    { "SteamUser", user_unavailable },
    { "SteamUserStats", unavailable },
    { "SteamUtils", unavailable },
    { NULL, NULL }
};

void ffx_steam_register(void) {
    win32hle_register(imports);
}
