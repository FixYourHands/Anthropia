#pragma once

namespace sim {

class SimEngine;
struct StorageTestAccess;

/// Passkey for structural mutators: position writes, Band/Settlement membership and band
/// splits. Each of these must update a second structure (ChunkGrid, the other civic container),
/// so only SimEngine may call them. Tests reach them through StorageTestAccess, which is defined
/// in tests/ only. Needs, emotions and other per-person setters do not take a key.
class EngineKey final {
    friend class SimEngine;
    friend struct StorageTestAccess;

    // User-declared and private, so `EngineKey{}` does not compile outside the friends.
    EngineKey() noexcept = default;
};

} // namespace sim
