project(
  'plainroot-modeler',
  'cpp',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: ['cpp_std=c++23', 'warning_level=3'],
)

toolkit_dep = dependency('plainroot-toolkit', method: 'pkg-config')
core_dep = dependency('plainroot-core', method: 'pkg-config')
json_dep = dependency('jansson', method: 'pkg-config')

model_include = include_directories('src')
model_library = static_library('modeler-document',
  ['src/model.cpp', 'src/model_file.cpp'],
  dependencies: [core_dep, json_dep],
)
model_dep = declare_dependency(
  link_with: model_library,
  include_directories: model_include,
  dependencies: [core_dep, json_dep],
)

document_test = executable('modeler-document-test', 'tests/document_test.cpp',
  dependencies: model_dep,
)
test('C4 document and atomic persistence', document_test,
  args: [files('fixtures/notes.model.json')],
)

diagram_library = static_library('modeler-diagram', 'src/diagram.cpp',
  dependencies: model_dep,
)
diagram_dep = declare_dependency(link_with: diagram_library,
  dependencies: model_dep,
)
diagram_test = executable('modeler-diagram-test', 'tests/diagram_test.cpp',
  dependencies: diagram_dep,
)
test('C4 diagram geometry and hit testing', diagram_test,
  args: [files('fixtures/notes.model.json')],
)
