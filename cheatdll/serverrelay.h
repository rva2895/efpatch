#pragma once

// Server-relay networking layer (docs/server-relay-design.md).
// Installs the H1/H2/H3 seams; dormant (full DP passthrough) until a server
// address is configured via the EFPATCH_SERVER environment variable.
void setServerRelayHooks();
