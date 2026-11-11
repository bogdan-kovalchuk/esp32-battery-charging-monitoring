#pragma once

#include <cstddef>

// The CA root is compiled in, while the TLS switch is a runtime setting. Also
// used by the static_assert in tls_config.h: a shorter text is no certificate.
constexpr size_t ROOT_CA_MIN_SIZE = 257;

constexpr bool serverTlsPossible(size_t rootCaSize) {
  return rootCaSize >= ROOT_CA_MIN_SIZE;
}

constexpr bool serverTlsAllowed(bool requested, size_t rootCaSize) {
  return !requested || serverTlsPossible(rootCaSize);
}
