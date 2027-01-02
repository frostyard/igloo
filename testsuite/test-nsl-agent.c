/* test-nsl-agent.c
 *
 * Copyright 2026 Brian Ketelsen
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Calls the agent's D-Bus methods on a private bus, with a stand-in for nsl:
 * SetConfig writes a real nsl.conf, and Spawn runs the real guest script on
 * this computer as if it were the machine.
 */

#include "config.h"

#include <fcntl.h>
#include <unistd.h>

#include <gio/gunixfdlist.h>
#include <gio/gunixinputstream.h>
#include <glib/gstdio.h>
#include <glib-unix.h>

#include "ptyxis-machines-impl.h"
#include "ptyxis-nsl-container.h"
#include "ptyxis-nsl-provider.h"

/* `nsl config` refuses a memory size of 9999, and `nsl run` runs what
 * follows "--" here, in the directory of --cd.
 */
static const char nsl_stub[] =
  "#!/bin/sh\n"
  "case \"$1\" in\n"
  "  version) echo 0.8.0 ;;\n"
  "  config)\n"
  "    if grep -q 9999 \"$XDG_CONFIG_HOME/nsl/nsl.conf\" 2>/dev/null; then\n"
  "      echo 'nsl: vm.memory is out of range' >&2\n"
  "      exit 1\n"
  "    fi ;;\n"
  "  run)\n"
  "    while [ \"$1\" != -- ]; do\n"
  "      if [ \"$1\" = --cd ]; then cd \"$2\"; fi\n"
  "      shift\n"
  "    done\n"
  "    shift\n"
  "    exec \"$@\" ;;\n"
  "esac\n";

/* The build environment has /.flatpak-info, so there the agent reaches the
 * host through flatpak-spawn.
 */
static const char flatpak_spawn_stub[] =
  "#!/bin/sh\n"
  "while :; do\n"
  "  case \"$1\" in\n"
  "    --directory=*) cd \"${1#--directory=}\" ;;\n"
  "    --env=*) export \"${1#--env=}\" ;;\n"
  "    --*) ;;\n"
  "    *) break ;;\n"
  "  esac\n"
  "  shift\n"
  "done\n"
  "exec \"$@\"\n";

static const char original[] =
  "# my settings\n"
  "[vm]\n"
  "# keep this small\n"
  "memory = 4\n";

static GDBusConnection *bus;
static char *root;
static char *home;
static char *bin;
static char *nsl;
static char *flatpak_spawn;
static char *conf;

static void
write_program (const char *path,
               const char *contents)
{
  g_autoptr(GError) error = NULL;

  g_file_set_contents (path, contents, -1, &error);
  g_assert_no_error (error);
  g_assert_cmpint (g_chmod (path, 0700), ==, 0);
}

static void
write_file (const char *path,
            const char *contents)
{
  g_autoptr(GError) error = NULL;

  g_file_set_contents (path, contents, -1, &error);
  g_assert_no_error (error);
}

static char *
read_file (const char *path)
{
  g_autoptr(GError) error = NULL;
  char *contents = NULL;

  g_file_get_contents (path, &contents, NULL, &error);
  g_assert_no_error (error);

  return contents;
}

static void
result_cb (GObject      *object,
           GAsyncResult *result,
           gpointer      user_data)
{
  GAsyncResult **out = user_data;

  *out = g_object_ref (result);
}

static void
wait_for (GAsyncResult **result)
{
  while (*result == NULL)
    g_main_context_iteration (NULL, TRUE);
}

/* Calls SetConfig with 1 setting and returns its error, if any */
static GError *
set_config (const char *key,
            const char *value)
{
  g_autoptr(GAsyncResult) result = NULL;
  g_autoptr(GVariant) reply = NULL;
  GVariantBuilder builder;
  GError *error = NULL;

  g_variant_builder_init (&builder, G_VARIANT_TYPE ("a{ss}"));
  g_variant_builder_add (&builder, "{ss}", key, value);

  g_dbus_connection_call (bus,
                          g_dbus_connection_get_unique_name (bus),
                          "/machines",
                          "org.gnome.Ptyxis.Machines",
                          "SetConfig",
                          g_variant_new ("(a{ss})", &builder),
                          NULL,
                          G_DBUS_CALL_FLAGS_NONE,
                          -1,
                          NULL,
                          result_cb,
                          &result);
  wait_for (&result);
  reply = g_dbus_connection_call_finish (bus, result, &error);

  return error;
}

static void
assert_config (const char *path,
               const char *expected)
{
  g_autofree char *contents = read_file (path);

  g_assert_cmpstr (contents, ==, expected);
}

static void
assert_rejected (const GError *error)
{
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_assert_nonnull (strstr (error->message, "vm.memory is out of range"));
}

static void
test_config_accepted (void)
{
  g_autoptr(GError) error = NULL;
  g_autofree char *contents = NULL;

  write_file (conf, original);

  error = set_config ("vm.memory", "6");
  g_assert_no_error (error);

  contents = read_file (conf);
  g_assert_nonnull (strstr (contents, "# my settings"));
  g_assert_nonnull (strstr (contents, "# keep this small"));
  g_assert_nonnull (strstr (contents, "memory=6"));

  g_assert_cmpint (g_unlink (conf), ==, 0);
}

static void
test_config_rejected (void)
{
  g_autoptr(GError) error = NULL;

  write_file (conf, original);

  error = set_config ("vm.memory", "9999");
  assert_rejected (error);
  assert_config (conf, original);

  g_assert_cmpint (g_unlink (conf), ==, 0);
}

static void
test_config_rejected_new_file (void)
{
  g_autoptr(GError) error = NULL;

  g_assert_false (g_file_test (conf, G_FILE_TEST_EXISTS));

  error = set_config ("vm.memory", "9999");
  assert_rejected (error);
  g_assert_false (g_file_test (conf, G_FILE_TEST_EXISTS));
}

static void
test_config_check_cannot_run (void)
{
  g_autoptr(GError) error = NULL;
  g_autofree char *path = g_strdup (g_getenv ("PATH"));

  write_file (conf, original);

  /* Neither nsl nor flatpak-spawn can be started */
  g_assert_cmpint (g_unlink (nsl), ==, 0);
  g_assert_cmpint (g_unlink (flatpak_spawn), ==, 0);
  g_setenv ("PATH", bin, TRUE);

  error = set_config ("vm.memory", "6");

  g_setenv ("PATH", path, TRUE);
  write_program (nsl, nsl_stub);
  write_program (flatpak_spawn, flatpak_spawn_stub);

  g_assert_nonnull (error);
  assert_config (conf, original);

  g_assert_cmpint (g_unlink (conf), ==, 0);
}

static void
test_config_symlink (void)
{
  g_autofree char *dotfiles = g_build_filename (root, "dotfiles.conf", NULL);
  g_autoptr(GError) error = NULL;
  g_autofree char *accepted = NULL;

  /* A relative link, as dotfiles tools make them */
  write_file (dotfiles, original);
  g_assert_cmpint (symlink ("../../dotfiles.conf", conf), ==, 0);

  error = set_config ("vm.memory", "9999");
  assert_rejected (error);
  g_assert_true (g_file_test (conf, G_FILE_TEST_IS_SYMLINK));
  assert_config (dotfiles, original);
  g_clear_error (&error);

  error = set_config ("vm.memory", "6");
  g_assert_no_error (error);
  g_assert_true (g_file_test (conf, G_FILE_TEST_IS_SYMLINK));
  accepted = read_file (dotfiles);
  g_assert_nonnull (strstr (accepted, "memory=6"));

  g_assert_cmpint (g_unlink (conf), ==, 0);
  g_assert_cmpint (g_unlink (dotfiles), ==, 0);
}

static void
test_config_symlink_new_target (void)
{
  g_autofree char *dotfiles = g_build_filename (root, "new-dotfiles.conf", NULL);
  g_autoptr(GError) error = NULL;
  g_autofree char *accepted = NULL;

  /* The link is there before the file it points to */
  g_assert_cmpint (symlink ("../../new-dotfiles.conf", conf), ==, 0);

  error = set_config ("vm.memory", "9999");
  assert_rejected (error);
  g_assert_true (g_file_test (conf, G_FILE_TEST_IS_SYMLINK));
  g_assert_false (g_file_test (dotfiles, G_FILE_TEST_EXISTS));
  g_clear_error (&error);

  error = set_config ("vm.memory", "6");
  g_assert_no_error (error);
  g_assert_true (g_file_test (conf, G_FILE_TEST_IS_SYMLINK));
  accepted = read_file (dotfiles);
  g_assert_nonnull (strstr (accepted, "memory=6"));

  g_assert_cmpint (g_unlink (conf), ==, 0);
  g_assert_cmpint (g_unlink (dotfiles), ==, 0);
}

static void
test_config_unreadable (void)
{
  g_autoptr(GError) error = NULL;

  write_file (conf, original);
  g_assert_cmpint (g_chmod (conf, 0), ==, 0);

  if (access (conf, R_OK) == 0)
    {
      g_test_skip ("this user can read a file without permissions");
      g_assert_cmpint (g_unlink (conf), ==, 0);
      return;
    }

  error = set_config ("vm.memory", "6");
  g_assert_nonnull (error);

  g_assert_cmpint (g_chmod (conf, 0600), ==, 0);
  assert_config (conf, original);

  g_assert_cmpint (g_unlink (conf), ==, 0);
}

/* Starts @argv in @container and returns what it prints */
static char *
spawn_output (PtyxisNslContainer *container,
              const char         *cwd,
              const char * const *argv)
{
  g_autoptr(GUnixFDList) fd_list = g_unix_fd_list_new ();
  g_autoptr(GAsyncResult) result = NULL;
  g_autoptr(GAsyncResult) read_result = NULL;
  g_autoptr(GInputStream) stream = NULL;
  g_autoptr(GVariant) reply = NULL;
  g_autoptr(GError) error = NULL;
  GVariantBuilder fds;
  GVariantBuilder env;
  char buffer[4096];
  gsize len = 0;
  int pipe_fds[2];
  int handle;

  g_unix_open_pipe (pipe_fds, O_CLOEXEC, &error);
  g_assert_no_error (error);

  handle = g_unix_fd_list_append (fd_list, pipe_fds[1], &error);
  g_assert_no_error (error);
  g_assert_true (g_close (pipe_fds[1], NULL));

  g_variant_builder_init (&fds, G_VARIANT_TYPE ("a{uh}"));
  g_variant_builder_add (&fds, "{uh}", 1, handle);
  g_variant_builder_init (&env, G_VARIANT_TYPE ("a{ss}"));
  g_variant_builder_add (&env, "{ss}", "SHELL", "/bin/echo");

  g_dbus_connection_call_with_unix_fd_list (bus,
                                            g_dbus_connection_get_unique_name (bus),
                                            g_dbus_interface_skeleton_get_object_path (G_DBUS_INTERFACE_SKELETON (container)),
                                            "org.gnome.Ptyxis.Container",
                                            "Spawn",
                                            g_variant_new ("(^ay^aaya{uh}a{ss})", cwd, argv, &fds, &env),
                                            NULL,
                                            G_DBUS_CALL_FLAGS_NONE,
                                            -1,
                                            fd_list,
                                            NULL,
                                            result_cb,
                                            &result);
  g_clear_object (&fd_list);
  wait_for (&result);
  reply = g_dbus_connection_call_with_unix_fd_list_finish (bus, NULL, result, &error);
  g_assert_no_error (error);

  stream = g_unix_input_stream_new (pipe_fds[0], TRUE);
  g_input_stream_read_all_async (stream, buffer, sizeof buffer - 1, G_PRIORITY_DEFAULT,
                                 NULL, result_cb, &read_result);
  wait_for (&read_result);
  g_input_stream_read_all_finish (stream, read_result, &len, &error);
  g_assert_no_error (error);
  buffer[len] = 0;

  return g_strdup (buffer);
}

static void
test_guest_script (void)
{
  /* An isolated machine is given the requested directory as it is */
  g_autoptr(PtyxisNslContainer) container = ptyxis_nsl_container_new (nsl, "sandbox", TRUE);
  g_autofree char *dir = g_build_filename (root, "a dir  with * spaces", NULL);
  g_autofree char *missing = g_build_filename (root, "missing", NULL);
  const char ready[] = "\033]666;vte.ext.igloo.nsl-ready=true\033\\";
  g_autofree char *expected_dir = g_strconcat (ready, dir, "\n", NULL);
  g_autofree char *expected_home = g_strconcat (ready, home, "\n", NULL);
  const char * const literal[] = { "printf", "[%s]", "a b", "*", "$(echo x)", "; true", "", NULL };
  const char * const pwd[] = { "pwd", "-P", NULL };
  const char * const absent[] = { "no-such-shell", NULL };
  g_autoptr(GError) error = NULL;
  g_autofree char *output = NULL;

  g_assert_cmpint (g_mkdir (dir, 0700), ==, 0);
  g_dbus_interface_skeleton_export (G_DBUS_INTERFACE_SKELETON (container), bus, "/container", &error);
  g_assert_no_error (error);

  /* The guest marks the handoff before the command writes any output. */
  /* Arguments arrive as they were, with no shell reading them. */
  output = spawn_output (container, dir, literal);
  g_assert_true (g_str_has_prefix (output, ready));
  g_assert_cmpstr (output + strlen (ready), ==, "[a b][*][$(echo x)][; true][]");
  g_clear_pointer (&output, g_free);

  output = spawn_output (container, dir, pwd);
  g_assert_cmpstr (output, ==, expected_dir);
  g_clear_pointer (&output, g_free);

  /* A directory the machine does not have gives the guest home */
  output = spawn_output (container, missing, pwd);
  g_assert_cmpstr (output, ==, expected_home);
  g_clear_pointer (&output, g_free);

  /* So does no directory at all, as in a fresh window */
  output = spawn_output (container, "", pwd);
  g_assert_cmpstr (output, ==, expected_home);
  g_clear_pointer (&output, g_free);

  /* A program the machine does not have gives the login shell */
  output = spawn_output (container, dir, absent);
  g_assert_true (g_str_has_prefix (output, ready));
  g_assert_cmpstr (output + strlen (ready), ==, "-l\n");

  g_dbus_interface_skeleton_unexport (G_DBUS_INTERFACE_SKELETON (container));
  g_assert_cmpint (g_rmdir (dir), ==, 0);
}

int
main (int argc,
      char *argv[])
{
  g_autoptr(PtyxisContainerProvider) provider = NULL;
  g_autoptr(PtyxisMachinesImpl) impl = NULL;
  g_autoptr(GTestDBus) dbus = NULL;
  g_autoptr(GError) error = NULL;
  g_autofree char *config = NULL;
  g_autofree char *data = NULL;
  g_autofree char *conf_dir = NULL;
  g_autofree char *tmp = NULL;
  g_autofree char *path = NULL;
  int ret;

  /* Everything lives in a directory of our own, so that neither the real
   * nsl.conf nor a real nsl can be reached.
   */
  tmp = g_dir_make_tmp ("test-nsl-agent-XXXXXX", &error);
  g_assert_no_error (error);
  root = realpath (tmp, NULL);
  g_assert_nonnull (root);
  home = g_build_filename (root, "home", NULL);
  bin = g_build_filename (root, "bin", NULL);
  config = g_build_filename (root, "config", NULL);
  data = g_build_filename (root, "data", NULL);
  conf_dir = g_build_filename (config, "nsl", NULL);
  conf = g_build_filename (conf_dir, "nsl.conf", NULL);
  nsl = g_build_filename (bin, "nsl", NULL);
  flatpak_spawn = g_build_filename (bin, "flatpak-spawn", NULL);

  g_assert_cmpint (g_mkdir (home, 0700), ==, 0);
  g_assert_cmpint (g_mkdir (bin, 0700), ==, 0);
  g_assert_cmpint (g_mkdir_with_parents (conf_dir, 0700), ==, 0);
  write_program (nsl, nsl_stub);
  write_program (flatpak_spawn, flatpak_spawn_stub);

  path = g_strconcat (bin, ":/usr/bin:/bin", NULL);
  g_setenv ("PATH", path, TRUE);
  g_setenv ("HOME", home, TRUE);
  g_setenv ("XDG_CONFIG_HOME", config, TRUE);
  g_setenv ("XDG_DATA_HOME", data, TRUE);
  g_setenv ("GIO_USE_VFS", "local", TRUE);
  g_unsetenv ("NSL_HOME");

  g_test_init (&argc, &argv, NULL);

  dbus = g_test_dbus_new (G_TEST_DBUS_NONE);
  g_test_dbus_up (dbus);
  bus = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
  g_assert_no_error (error);

  provider = ptyxis_nsl_provider_new ();
  g_assert_cmpstr (ptyxis_nsl_provider_get_nsl_path (PTYXIS_NSL_PROVIDER (provider)), ==, nsl);
  impl = ptyxis_machines_impl_new (PTYXIS_NSL_PROVIDER (provider));
  g_dbus_interface_skeleton_export (G_DBUS_INTERFACE_SKELETON (impl), bus, "/machines", &error);
  g_assert_no_error (error);

  g_test_add_func ("/Ptyxis/NslAgent/config-accepted", test_config_accepted);
  g_test_add_func ("/Ptyxis/NslAgent/config-rejected", test_config_rejected);
  g_test_add_func ("/Ptyxis/NslAgent/config-rejected-new-file", test_config_rejected_new_file);
  g_test_add_func ("/Ptyxis/NslAgent/config-check-cannot-run", test_config_check_cannot_run);
  g_test_add_func ("/Ptyxis/NslAgent/config-symlink", test_config_symlink);
  g_test_add_func ("/Ptyxis/NslAgent/config-symlink-new-target", test_config_symlink_new_target);
  g_test_add_func ("/Ptyxis/NslAgent/config-unreadable", test_config_unreadable);
  g_test_add_func ("/Ptyxis/NslAgent/guest-script", test_guest_script);
  ret = g_test_run ();

  /* The bus goes down once nothing holds its connection */
  g_dbus_interface_skeleton_unexport (G_DBUS_INTERFACE_SKELETON (impl));
  g_clear_object (&impl);
  g_clear_object (&provider);
  while (g_main_context_iteration (NULL, FALSE))
    ;
  g_clear_object (&bus);
  g_test_dbus_down (dbus);

  g_unlink (nsl);
  g_unlink (flatpak_spawn);
  g_rmdir (bin);
  g_rmdir (home);
  g_rmdir (conf_dir);
  g_rmdir (config);
  g_rmdir (data);
  g_rmdir (root);

  return ret;
}
