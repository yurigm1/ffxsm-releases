// SPDX-License-Identifier: MIT
// GAME FILE. The editable form of one FFX / FFX-2 / Last Mission slot, as the framework holds it (EditCtx::base / cur).
// The format is plain (8-byte prefix + PC layout + CRC-16), so the Doc is the file bytes plus the kind of slot: FFX-2 and
// Last Mission files have the same size and checksum, only the file name tells them apart: the contract's doc_open() gets it
// (template 1.3.0) and the Doc keeps the kind for doc_file() and the mod screens.
#pragma once
#include <cstdint>
#include <vector>

#include "ffxsm/save.h"

namespace ffsm::game {

struct Doc {
    ffxsm::GameKind game = ffxsm::GameKind::Unknown;
    std::vector<uint8_t> bytes;  // the slot file; the CRC is fixed by doc_file() / finalize()
};

}  // namespace ffsm::game
