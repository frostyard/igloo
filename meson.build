project('ptyxis', 'c',
          version: '50.2',
    meson_version: '>= 1.0.0',
  default_options: [ 'warning_level=2', 'werror=false', 'c_std=gnu11', ],
)

cc = meson.get_compiler('c')

i18n = import('i18n')
gnome = import('gnome')

app_schema_id = get_option('gschema-id')
app_schema_path = get_option('gschema-path')

# Igloo is this fork's name; the other choices are upstream Ptyxis's.
app_is_igloo = get_option('generic') == 'igloo'
app_is_generic = get_option('generic') not in ['ptyxis', 'igloo']
app_is_builder = get_option('generic') == 'builder'
app_id = get_option('app-id')
app_is_snow_terminal = get_option('snow-terminal')
if app_is_snow_terminal and not app_is_igloo
  error('snow-terminal requires the Igloo variant')
endif
app_binary = app_is_snow_terminal ? 'igloo-terminal' : 'ptyxis'

if app_is_igloo
  default_app_id = 'org.frostyard.Igloo'
  default_schema_path = '/org/frostyard/Igloo/'
else
  default_app_id = 'org.gnome.Ptyxis'
  default_schema_path = '/org/gnome/Ptyxis/'
endif

if get_option('development')
  if app_id == ''
    app_id = default_app_id + '.Devel'
  endif
  if app_schema_path == ''
    app_schema_path = default_schema_path + 'Devel/'
  endif
else
  if app_id == ''
    app_id = default_app_id
  endif
  if app_schema_path == ''
    app_schema_path = default_schema_path
  endif
endif

if app_schema_id == ''
  if get_option('development')
    app_schema_id = default_app_id + '.Devel'
  else
    app_schema_id = default_app_id
  endif
endif

# Igloo was named io.github.frostyard.Igloo before it followed core ADR-0016
# (application IDs are org.frostyard.<AppName>). It migrates the user settings
# and files of that name once, in src/ptyxis-igloo-migration.c. A build that
# takes its names from an explicit option keeps no previous name: whoever
# chose the option chose the names.
igloo_previous_app_id = ''
igloo_previous_schema_path = ''

if app_is_igloo and \
   get_option('app-id') == '' and \
   get_option('gschema-id') == '' and \
   get_option('gschema-path') == ''
  igloo_previous_app_id = 'io.github.frostyard.Igloo'
  igloo_previous_schema_path = '/io/github/frostyard/Igloo/'

  if get_option('development')
    igloo_previous_app_id = '@0@.Devel'.format(igloo_previous_app_id)
    igloo_previous_schema_path = '@0@Devel/'.format(igloo_previous_schema_path)
  endif
endif

# Only the Flatpak build announces its old Flatpak ID in launcher metadata.
if igloo_previous_app_id != '' and not app_is_snow_terminal
  app_renamed_from = 'X-Flatpak-RenamedFrom=@0@.desktop;'.format(igloo_previous_app_id)
  app_replaces = '  <replaces><id>@0@</id></replaces>'.format(igloo_previous_app_id)
else
  app_renamed_from = ''
  app_replaces = ''
endif

app_schema_profile_id = '@0@.Profile'.format(app_schema_id)
app_schema_shortcuts_id = '@0@.Shortcuts'.format(app_schema_id)
app_schema_shortcuts_path = '@0@Shortcuts/'.format(app_schema_path)

glib_req_version = '2.80'
gtk_req_version = '4.14'
adwaita_req_version = '1.8'
json_glib_req_version = '1.6'
vte_req_version = '0.79'

glib_req = '>= @0@'.format(glib_req_version)
gtk_req = '>= @0@'.format(gtk_req_version)
adwaita_req = '>= @0@'.format(adwaita_req_version)
json_glib_req = '>= @0@'.format(json_glib_req_version)
vte_req = '>= @0@'.format(vte_req_version)

# Various optimizations for non-debug builds including disabling of
# cast checks, asserts, and additional link options.
release_link_args = []
test_link_args = [
  '-Wl,-z,defs',   # Detect and reject underlinking
  '-Wl,-z,now',    # Disable lazy binding
  '-Wl,-z,relro',  # Read-only segments after relocation
]
if not get_option('buildtype').startswith('debug')
  add_global_arguments([
    '-DG_DISABLE_ASSERT',
    '-DG_DISABLE_CAST_CHECKS',
  ], language: 'c')
  test_link_args += ['-Wl,-Bsymbolic', '-fno-plt']
endif

config_h = configuration_data()
config_h.set_quoted('APP_ID', app_id)
config_h.set_quoted('APP_SCHEMA_ID', app_schema_id)
config_h.set_quoted('APP_SCHEMA_PATH', app_schema_path)
config_h.set_quoted('APP_SCHEMA_PROFILE_ID', app_schema_profile_id)
config_h.set_quoted('APP_SCHEMA_SHORTCUTS_ID', app_schema_shortcuts_id)
config_h.set_quoted('APP_SCHEMA_SHORTCUTS_PATH', app_schema_shortcuts_path)
config_h.set_quoted('PACKAGE_VERSION', meson.project_version())
config_h.set_quoted('GETTEXT_PACKAGE', 'ptyxis')
config_h.set_quoted('LOCALEDIR', get_option('prefix') / get_option('localedir'))
# LIBEXECDIR must be expanded in config.h
config_h.set_quoted('LIBEXECDIR', get_option('prefix') / get_option('libexecdir'))
if app_is_igloo
  config_h.set_quoted('PACKAGE_WEBSITE', 'https://github.com/frostyard/igloo')
  config_h.set_quoted('PACKAGE_NAME', 'Igloo')
else
  config_h.set_quoted('PACKAGE_WEBSITE', 'https://gitlab.gnome.org/chergert/ptyxis')
  config_h.set_quoted('PACKAGE_NAME', 'Ptyxis')
endif
if igloo_previous_app_id != ''
  config_h.set_quoted('IGLOO_PREVIOUS_APP_ID', igloo_previous_app_id)
  config_h.set_quoted('IGLOO_PREVIOUS_SCHEMA_PATH', igloo_previous_schema_path)
endif
config_h.set_quoted('PACKAGE_ICON_NAME', app_id)
config_h.set10('DEVELOPMENT_BUILD', get_option('development'))
config_h.set10('APP_IS_IGLOO', app_is_igloo)
config_h.set10('APP_IS_SNOW_TERMINAL', app_is_snow_terminal)
config_h.set_quoted('APP_BINARY', app_binary)
config_h.set10('APP_IS_GENERIC', app_is_generic)
config_h.set10('APP_IS_BUILDER', app_is_builder)

summary('Application ID', app_id)
summary('GSchema ID Prefix', app_schema_id)
summary('GSchema Path Prefix', app_schema_path)
summary('Development Banner', get_option('development'))
summary('Generic', app_is_generic)

check_functions = [
  ['HAVE_GRANTPT', 'grantpt'],
  ['HAVE_POSIX_OPENPT', 'posix_openpt'],
  ['HAVE_PTSNAME', 'ptsname'],
  ['HAVE_PTSNAME_R', 'ptsname_r'],
  ['HAVE_UNLOCKPT', 'unlockpt'],
]
foreach func: check_functions
  config_h.set(func[0], cc.has_function(func[1]))
endforeach

project_c_args = []
test_c_args = [
  '-Wcast-align',
  '-Wdeclaration-after-statement',
  '-Werror=address',
  '-Werror=array-bounds',
  '-Werror=empty-body',
  '-Werror=implicit',
  '-Werror=implicit-function-declaration',
  '-Werror=incompatible-pointer-types',
  '-Werror=init-self',
  '-Werror=int-conversion',
  '-Werror=int-to-pointer-cast',
  '-Werror=main',
  '-Werror=misleading-indentation',
  '-Werror=missing-braces',
  '-Werror=missing-include-dirs',
  '-Werror=nonnull',
  '-Werror=overflow',
  '-Werror=parenthesis',
  '-Werror=pointer-arith',
  '-Werror=pointer-to-int-cast',
  '-Werror=redundant-decls',
  '-Werror=return-type',
  '-Werror=sequence-point',
  '-Werror=shadow',
  '-Werror=strict-prototypes',
  '-Werror=trigraphs',
  '-Werror=undef',
  '-Werror=write-strings',
  '-Wformat-nonliteral',
  '-Wignored-qualifiers',
  '-Wimplicit-function-declaration',
  '-Wlogical-op',
  '-Wmissing-format-attribute',
  '-Wmissing-include-dirs',
  '-Wmissing-noreturn',
  '-Wnested-externs',
  '-Wno-cast-function-type',
  '-Wno-dangling-pointer',
  '-Wno-missing-field-initializers',
  '-Wno-sign-compare',
  '-Wno-unused-parameter',
  '-Wold-style-definition',
  '-Wpointer-arith',
  '-Wredundant-decls',
  '-Wstrict-prototypes',
  '-Wswitch-default',
  '-Wswitch-enum',
  '-Wundef',
  '-Wuninitialized',
  '-Wunused',
  '-fno-strict-aliasing',
  ['-Werror=format-security', '-Werror=format=2'],
]
if cc.has_multi_arguments('-Wmissing-declarations')
  project_c_args += '-Wmissing-declarations'
endif
if get_option('buildtype') != 'plain'
  test_c_args += '-fstack-protector-strong'
endif
foreach arg: test_c_args
  if cc.has_multi_arguments(arg)
    project_c_args += arg
  endif
endforeach
add_project_arguments(project_c_args, language: 'c')

foreach link_arg: test_link_args
  if cc.has_link_argument(link_arg)
    release_link_args += link_arg
  endif
endforeach

subdir('data')
subdir('agent')
subdir('src')
subdir('po')
subdir('man')
subdir('testsuite')

configure_file(output: 'config.h', configuration: config_h)

gnome.post_install(
     glib_compile_schemas: true,
    gtk_update_icon_cache: true,
  update_desktop_database: true,
)
