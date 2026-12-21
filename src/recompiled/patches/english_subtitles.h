#pragma once
#include <cstdint>
#include <filesystem>

namespace patches {

// Builds (or validates cached) config/ig_msg_e_subs.obj from the player's own PAL Xbox
// Media\msg\ig_msg_e.obj by injecting all 271 English subtitles into message table 53.
// Subtitle XOR payload derived from karas84/ProjectZeroUndub (MIT License, Copyright 2022 karas84).
bool EnsureEnglishSubtitlesFile(std::filesystem::path& out_path, uint32_t& out_size);

}  // namespace patches
