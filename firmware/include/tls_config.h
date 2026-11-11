#pragma once

#include "../src/server_tls.h"

#ifdef BATTERY_MONITOR_CI
#include "ci_secrets.h"
#else
#include "secrets.h"
#endif

// TLS is optional. Existing private secrets.h files from before TLS support
// keep using HTTP until the operator opts in explicitly.
#ifndef SERVER_USE_TLS
#define SERVER_USE_TLS 0
#endif

#ifndef SERVER_ROOT_CA
#define SERVER_ROOT_CA ""
#endif

#if SERVER_USE_TLS
static_assert(serverTlsPossible(sizeof(SERVER_ROOT_CA)),
              "secrets.h: SERVER_ROOT_CA must contain the PEM root CA used "
              "to validate the backend certificate.");
#endif
