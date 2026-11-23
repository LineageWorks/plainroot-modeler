#pragma once

#include "model.hpp"

#include <plainroot/i18n/i18n.h>

#include <string_view>

#define _(message) plainroot_i18n_gettext_v1("plainroot-modeler", message)

namespace plainroot::modeler {

inline std::uint32_t length(std::string_view text) {
  return static_cast<std::uint32_t>(text.size());
}

inline const char *kind_name(ElementKind kind) {
  switch (kind) {
  case ElementKind::person:
    return _("Person");
  case ElementKind::container:
    return _("Container");
  case ElementKind::system:
    return _("Software system");
  }
  return "";
}

} // namespace plainroot::modeler
