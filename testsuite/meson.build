test_env = [
  'G_TEST_SRCDIR=@0@'.format(meson.current_source_dir()),
  'G_TEST_BUILDDIR=@0@'.format(meson.current_build_dir()),
  'G_DEBUG=gc-friendly',
  'GSETTINGS_BACKEND=memory',
  'MALLOC_CHECK_=2',
]

testsuite_c_args = [
  '-DG_LOG_DOMAIN="ptyxis"',
  '-DDISABLE_AGENT_ENTRY_POINT',
  '-DG_ENABLE_DEBUG',
  '-UG_DISABLE_ASSERT',
  '-UG_DISABLE_CAST_CHECKS',
]

testsuite = {
  'test-nsl' : {},
  'test-nsl-agent' : {},
  'test-podman' : {},
  'test-launch' : {},
  'test-machine-util' : {'sources': files('../src/ptyxis-machine-util.c')},
  'test-igloo-migration' : {'sources': files('../src/ptyxis-igloo-migration.c')},
}

testsuite_deps = [
  ptyxis_agent_deps,
]

foreach test, params: testsuite
  test_exe = executable(test,
    ['@0@.c'.format(test)] + params.get('sources', ptyxis_agent_sources),
                 c_args: testsuite_c_args,
           dependencies: testsuite_deps,
    include_directories: [include_directories('..'), include_directories('.'), include_directories('../agent'), include_directories('../src')],
  )
  if not params.get('skip', false)
    test(test, test_exe, env: test_env)
  endif
endforeach

if app_is_snow_terminal
  test('native-command-help', find_program('xvfb-run'),
    args: ['-a', find_program('python3').full_path(), files('test-native-help.py'), app_exe],
    env: test_env + ['LC_ALL=C', 'GTK_A11Y=none'],
  )
  native_migration_test = executable('test-native-migration',
    ['test-native-migration.c', '../src/ptyxis-native-migration.c'],
    dependencies: dconf,
    include_directories: include_directories('..', '../src'),
  )
  # Compile only Igloo's schema into an isolated directory for the dconf test.
  native_test_schemas = custom_target('native-test-schemas',
    input: app_schema_xml,
    output: 'gschemas.compiled',
    command: [find_program('glib-compile-schemas'), '--strict', '--targetdir',
              meson.current_build_dir(), meson.project_build_root() / 'src'],
  )
  test('native-ptyxis-migration', find_program('sh'),
    args: [files('test-native-migration.sh'), meson.current_build_dir(), native_migration_test],
    depends: native_test_schemas,
  )
  test('nautilus-igloo-menu', find_program('python3'),
    args: [files('test-nautilus.py'), files('../data/igloo-nautilus.py')],
  )
endif
