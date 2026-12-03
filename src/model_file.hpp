#pragma once

#include "model.hpp"

#include <plainroot/core/filesystem.h>

#include <expected>
#include <string_view>

namespace plainroot::modeler {

std::expected<std::string, Issue> encode(const Model &model);
std::expected<Model, Issue> decode(std::string_view bytes);

struct FileError {
  plainroot_core_fs_result_v1 result{PLAINROOT_CORE_FS_OK};
  std::optional<Issue> issue;
};

enum class SaveOutcome { durable, durability_unconfirmed };

std::expected<Model, FileError> read_model(std::string_view path,
                                          std::string *file_bytes = nullptr);
std::expected<SaveOutcome, FileError>
write_model(std::string_view path, const Model &model, bool replace_existing,
            std::optional<std::string_view> expected_bytes = std::nullopt,
            std::string *saved_bytes = nullptr);

} // namespace plainroot::modeler
