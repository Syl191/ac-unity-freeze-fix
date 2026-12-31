/* The game is told that there is no network, so that it does not wait for
 * servers that it cannot reach. This is not what fixes the freezes. Its online
 * menus show an error and some settings are locked.
 *
 * The entry of each function is overwritten with a few bytes. Functions are
 * found by name: nothing here depends on the version of the game. */
#include <stdint.h>
#include <string.h>

#include <ps5/kernel.h>

#include "log.h"
#include "offline.h"

enum { LIB_CTL, LIB_NET, LIB_NP, LIB_NPAUTH, LIB_NPWEB, LIB_HTTP, NLIBS };

static const char *const g_libs[NLIBS] = {
  [LIB_CTL]    = "libSceNetCtl.sprx",
  [LIB_NET]    = "libSceNet.sprx",
  [LIB_NP]     = "libSceNpManager.sprx",
  [LIB_NPAUTH] = "libSceNpAuth.sprx",
  [LIB_NPWEB]  = "libSceNpWebApi.sprx",
  [LIB_HTTP]   = "libSceHttp.sprx",
};

typedef struct stub {
  int         lib;
  int         required;
  const char *sym;
  uint8_t     len;
  uint8_t     code[9];
} stub_t;

/* mov eax, imm32 ; ret */
#define RET(v) 6, {0xb8, (v) & 0xff, ((v) >> 8) & 0xff, ((v) >> 16) & 0xff, \
                   ((v) >> 24) & 0xff, 0xc3}
/* xor eax, eax ; mov [rdi], eax ; ret            ->  *arg1 = 0; return 0 */
#define ARG1_0 5, {0x31, 0xc0, 0x89, 0x07, 0xc3}
/* xor eax, eax ; mov [rsi], eax ; ret            ->  *arg2 = 0; return 0 */
#define ARG2_0 5, {0x31, 0xc0, 0x89, 0x06, 0xc3}
/* mov dword [rsi], 1 ; xor eax, eax ; ret        ->  *arg2 = 1; return 0 */
#define ARG2_1 9, {0xc7, 0x06, 1, 0, 0, 0, 0x31, 0xc0, 0xc3}

#define ERR_NET_ENETUNREACH   0x80410133u
#define ERR_RESOLVER_ENOHOST  0x804101e6u
#define ERR_CTL_NOT_CONNECTED 0x80412108u
#define ERR_NP_SIGNED_OUT     0x80550006u
#define ERR_WEBAPI_SIGNED_OUT 0x80552907u
#define ERR_HTTP_ENOHOST      0x80436007u

static const stub_t g_stubs[] = {
  /* No network */
  {LIB_CTL, 1, "sceNetCtlGetState",        ARG1_0},
  {LIB_CTL, 0, "sceNetCtlGetStateV6",      ARG1_0},
  {LIB_CTL, 1, "sceNetCtlGetInfo",         RET(ERR_CTL_NOT_CONNECTED)},
  {LIB_CTL, 0, "sceNetCtlGetInfoV6",       RET(ERR_CTL_NOT_CONNECTED)},
  {LIB_NET, 1, "sceNetResolverStartNtoa",  RET(ERR_RESOLVER_ENOHOST)},
  {LIB_NET, 0, "sceNetResolverStartNtoa6", RET(ERR_RESOLVER_ENOHOST)},
  {LIB_NET, 0, "sceNetResolverStartNtoaMultipleRecords",
                                           RET(ERR_RESOLVER_ENOHOST)},
  {LIB_NET, 1, "sceNetConnect",            RET(ERR_NET_ENETUNREACH)},
  /* Signed out of PSN: state 1 = signed out, reachability 0 = unavailable */
  {LIB_NP, 1, "sceNpGetState",               ARG2_1},
  {LIB_NP, 0, "sceNpGetNpReachabilityState", ARG2_0},
  {LIB_NP, 0, "sceNpCheckNpAvailability",    RET(ERR_NP_SIGNED_OUT)},
  {LIB_NP, 0, "sceNpCheckNpAvailabilityA",   RET(ERR_NP_SIGNED_OUT)},
  {LIB_NP, 0, "sceNpCheckNpReachability",    RET(ERR_NP_SIGNED_OUT)},
  {LIB_NP, 0, "sceNpCheckPlus",              RET(ERR_NP_SIGNED_OUT)},
  {LIB_NPAUTH, 0, "sceNpAuthGetAuthorizationCode",  RET(ERR_NP_SIGNED_OUT)},
  {LIB_NPAUTH, 0, "sceNpAuthGetAuthorizationCodeA", RET(ERR_NP_SIGNED_OUT)},
  {LIB_NPAUTH, 0, "sceNpAuthGetIdToken",            RET(ERR_NP_SIGNED_OUT)},
  {LIB_NPAUTH, 0, "sceNpAuthGetIdTokenA",           RET(ERR_NP_SIGNED_OUT)},
  {LIB_NPWEB, 0, "sceNpWebApiSendRequest",           RET(ERR_WEBAPI_SIGNED_OUT)},
  {LIB_NPWEB, 0, "sceNpWebApiSendRequest2",          RET(ERR_WEBAPI_SIGNED_OUT)},
  {LIB_NPWEB, 0, "sceNpWebApiSendMultipartRequest",  RET(ERR_WEBAPI_SIGNED_OUT)},
  {LIB_NPWEB, 0, "sceNpWebApiSendMultipartRequest2", RET(ERR_WEBAPI_SIGNED_OUT)},
  /* HTTP requests, which is how the Ubisoft services are normally reached */
  {LIB_HTTP, 0, "sceHttpSendRequest", RET(ERR_HTTP_ENOHOST)},
};
#define NSTUBS ((int)(sizeof(g_stubs) / sizeof(g_stubs[0])))

patch_result_t
offline_mode(pid_t pid, uint32_t *done) {
  uint64_t addr[NSTUBS] = {0};
  uint32_t fresh = 0, handle;
  int found = 0, written = 0, failed = 0;

  // Everything is looked up first, so that the game is stopped only briefly.
  for(int lib = 0; lib < NLIBS; lib++) {
    if((*done & 1u << lib) || kernel_dynlib_handle(pid, g_libs[lib], &handle)) {
      continue;
    }
    fresh |= 1u << lib;
    for(int i = 0; i < NSTUBS; i++) {
      if(g_stubs[i].lib != lib) {
        continue;
      }
      addr[i] = (uint64_t)kernel_dynlib_dlsym(pid, handle, g_stubs[i].sym);
      if(addr[i]) {
        found++;
      } else {
        say("offline mode: %s not found", g_stubs[i].sym);
        failed |= g_stubs[i].required;
      }
    }
  }

  if(found) {
    if(game_stop(pid)) {
      return PATCH_LATER;
    }
    for(int i = 0; i < NSTUBS; i++) {
      if(!addr[i]) {
        continue;
      }
      if(game_write(pid, addr[i], g_stubs[i].code, g_stubs[i].len)) {
        say("offline mode: %s not patched", g_stubs[i].sym);
        failed |= g_stubs[i].required;
      } else {
        written++;
      }
    }
    if(game_resume(pid)) {
      return PATCH_FAILED;
    }
    say("offline mode: %d functions patched", written);
  }
  *done |= fresh;
  if(failed) {
    return PATCH_FAILED;
  }
  return *done == (1u << NLIBS) - 1 ? PATCH_DONE : PATCH_LATER;
}
