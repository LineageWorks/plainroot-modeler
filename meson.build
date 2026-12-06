project(
  'plainroot-modeler',
  'cpp',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: ['cpp_std=c++23', 'warning_level=3'],
)

toolkit_dep = dependency('plainroot-toolkit', version: '>= 0.25.0', method: 'pkg-config')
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
test('Flowchart profile and native persistence', document_test,
  args: [files('fixtures/decision.flowchart.model.json'), '--flowchart'],
)
test('ERD validation and native persistence', document_test,
  args: [files('fixtures/orders.erd.model.json'), '--erd'],
)
test('UML class validation and native persistence', document_test,
  args: [files('fixtures/library.uml-class.model.json'), '--uml-class'],
)
test('BPMN process validation and native persistence', document_test,
  args: [files('fixtures/review.bpmn.model.json'), '--bpmn'],
)
test('SysML requirements validation and native persistence', document_test,
  args: [files('fixtures/offline-drafts.sysml.model.json'), '--sysml'],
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

proposals_library = static_library('modeler-proposals', 'src/proposals.cpp',
  dependencies: model_dep,
)
proposals_dep = declare_dependency(link_with: proposals_library,
  dependencies: model_dep,
)
proposal_test = executable('modeler-proposal-test', 'tests/proposal_test.cpp',
  dependencies: proposals_dep,
)
test('C4 proposal revision and review', proposal_test,
  args: [files('fixtures/notes.model.json')],
)

ui_dep = dependency('plainroot-ui', method: 'pkg-config')
render_dep = dependency('plainroot-render', method: 'pkg-config')
i18n_dep = dependency('plainroot-i18n', method: 'pkg-config')
icu_dep = dependency('icu-uc', method: 'pkg-config')
data_path = get_option('prefix') / get_option('datadir') / 'plainroot-modeler'
locale_path = get_option('prefix') / get_option('localedir')
threads_dep = dependency('threads')
window_cpp_args = []
if meson.get_compiler('cpp').links('''
  #include <plainroot/toolkit/toolkit.h>
  int main() {
    plainroot_toolkit_window_options_v2 options{};
    options.presentation = PLAINROOT_TOOLKIT_WINDOW_PRESENTATION_PREFER_DIRECT;
    return plainroot_toolkit_window_create_v2(
        nullptr, &options, nullptr, nullptr, nullptr, nullptr, 0);
  }
''', dependencies: toolkit_dep, name: 'Plainroot Toolkit direct presentation')
  window_cpp_args += ['-DMODELER_TOOLKIT_DIRECT_PRESENTATION']
endif
workspace_cpp_args = []
if meson.get_compiler('cpp').links('''
  #include <plainroot/ui/widgets.h>
  int main() {
    static_assert(PLAINROOT_UI_EVENT_HANDLED_REPAINT != PLAINROOT_UI_EVENT_HANDLED);
    return plainroot_ui_context_set_layout_reuse_v1(nullptr, 1);
  }
''', dependencies: [ui_dep, i18n_dep], name: 'Plainroot UI layout reuse')
  workspace_cpp_args += ['-DMODELER_UI_LAYOUT_REUSE']
endif
mcp_library = static_library('modeler-mcp', ['src/mcp.cpp', 'src/mcp_local.cpp'],
  dependencies: [proposals_dep, toolkit_dep, threads_dep],
)
mcp_dep = declare_dependency(link_with: mcp_library,
  dependencies: [proposals_dep, toolkit_dep, threads_dep],
)

workspace_library = static_library('modeler-workspace',
  ['src/workspace.cpp', 'src/workspace_edit.cpp', 'src/workspace_form.cpp',
   'src/workspace_files.cpp', 'src/workspace_proposals.cpp', 'src/canvas.cpp'],
  cpp_args: workspace_cpp_args,
  dependencies: [diagram_dep, toolkit_dep, ui_dep, render_dep, i18n_dep, mcp_dep, icu_dep],
)
workspace_dep = declare_dependency(link_with: workspace_library,
  dependencies: [diagram_dep, toolkit_dep, ui_dep, render_dep, i18n_dep, mcp_dep, icu_dep],
)
workspace_test = executable('modeler-workspace-test', 'tests/workspace_test.cpp',
  dependencies: workspace_dep,
)
test('C4 workspace input, layout and accessibility', workspace_test,
  args: [files('fixtures/notes.model.json')],
)
test('Flowchart workspace authoring', workspace_test,
  args: [files('fixtures/notes.model.json'), '--flowchart'],
)
test('ERD workspace authoring', workspace_test,
  args: [files('fixtures/notes.model.json'), '--erd'],
)
test('UML class workspace authoring', workspace_test,
  args: [files('fixtures/notes.model.json'), '--uml-class'],
)
test('BPMN workspace authoring', workspace_test,
  args: [files('fixtures/notes.model.json'), '--bpmn'],
)
test('SysML workspace authoring', workspace_test,
  args: [files('fixtures/notes.model.json'), '--sysml'],
)
notes_example = configure_file(
  input: 'src/notes_example.hpp.in',
  output: 'notes_example.hpp',
  configuration: {'NOTES_EXAMPLE': import('fs').read('fixtures/notes.model.json')},
)
python = import('python').find_installation()
brand = custom_target('modeler-brand',
  input: 'data/org.plainroot.modeler.png',
  output: 'modeler_brand.hpp',
  command: [python, files('data/embed_brand.py'), '@INPUT@', '@OUTPUT@'],
  install: false,
)
image_dep = dependency('plainroot-image', method: 'pkg-config')
executable('plainroot-modeler',
  ['src/main.cpp', notes_example, brand],
  dependencies: [workspace_dep, image_dep],
  cpp_args: window_cpp_args + [
    '-DMODELER_LOCALE_DIR="@0@"'.format(locale_path),
  ],
  install: true,
)
install_data('fixtures/notes.model.json', 'fixtures/decision.flowchart.model.json',
  'fixtures/orders.erd.model.json', 'fixtures/library.uml-class.model.json',
  'fixtures/review.bpmn.model.json', 'fixtures/offline-drafts.sysml.model.json',
  install_dir: data_path,
)
install_data('data/org.plainroot.modeler.desktop',
  install_dir: get_option('datadir') / 'applications',
)
install_data('data/org.plainroot.modeler.png',
  install_dir: get_option('datadir') / 'icons/hicolor/128x128/apps',
)
subdir('po')

scale_fixtures = custom_target('modeler-scale-fixtures',
  input: 'tests/scale_fixtures.py',
  output: ['scale-100.model.json', 'scale-1000.model.json'],
  command: [python, '@INPUT@', '@OUTDIR@'],
  build_by_default: true,
)
scale_test = executable('modeler-scale-test', 'tests/scale_test.cpp',
  dependencies: diagram_dep,
)
test('C4 scale picks and persistence', scale_test, args: scale_fixtures)
test('C4 medium fixture workspace layout', workspace_test,
  args: [scale_fixtures[0], '--layout-only'],
)
test('C4 large fixture workspace layout', workspace_test,
  args: [scale_fixtures[1], '--layout-only'],
)
executable('modeler-presentation-probe', 'tests/presentation_probe.cpp',
  cpp_args: window_cpp_args,
  dependencies: workspace_dep,
)
