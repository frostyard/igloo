/* test-launch.c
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

#include <glib/gstdio.h>
#include <gio/gio.h>

#include "ptyxis-podman-provider.h"
#include "ptyxis-run-context.h"

static void
write_program (const char *path,
               const char *script)
{
  g_autoptr(GError) error = NULL;

  g_assert_true (g_file_set_contents (path, script, -1, &error));
  g_assert_no_error (error);
  g_assert_cmpint (g_chmod (path, 0700), ==, 0);
}

static void
test_scope (gconstpointer data)
{
  int version = GPOINTER_TO_INT (data);

  /* Each version runs separately because the real probe caches its result. */
  if (g_test_subprocess ())
    {
      g_autoptr(PtyxisRunContext) context = ptyxis_run_context_new ();
      g_autoptr(GSubprocess) subprocess = NULL;
      g_autoptr(GError) error = NULL;
      g_autofree char *output = NULL;
      const char * const *argv;

      ptyxis_run_context_push_scope (context);
      ptyxis_run_context_append_argv (context, "/bin/echo");
      ptyxis_run_context_append_argv (context, "a $HOME ${USER} $$");
      subprocess = ptyxis_run_context_spawn_with_flags (context, G_SUBPROCESS_FLAGS_STDOUT_PIPE, &error);
      g_assert_no_error (error);
      g_assert_nonnull (subprocess);
      g_assert_true (g_subprocess_communicate_utf8 (subprocess, NULL, NULL, &output, NULL, &error));
      g_assert_no_error (error);
      g_assert_true (g_subprocess_get_successful (subprocess));
      g_assert_cmpstr (output, ==, "a $HOME ${USER} $$\n");

      argv = ptyxis_run_context_get_argv (context);
      g_assert_cmpstr (argv[0], ==, version < 240 ? "/bin/echo" : "systemd-run");
      g_assert_cmpint (g_strv_contains (argv, "--expand-environment=no"), ==, version >= 254);
    }
  else
    {
      g_autoptr(GError) error = NULL;
      g_auto(GStrv) env = g_get_environ ();
      g_autofree char *dir = g_dir_make_tmp ("igloo-scope-XXXXXX", &error);
      g_autofree char *systemd_run = NULL;
      g_autofree char *script = NULL;

      g_assert_no_error (error);
      systemd_run = g_build_filename (dir, "systemd-run", NULL);
      script = g_strdup_printf ("#!/bin/sh\n"
                                "if [ \"$1\" = --version ]; then echo 'systemd %d'; exit; fi\n"
                                "while [ \"${1#--}\" != \"$1\" ]; do shift; done\n"
                                "exec \"$@\"\n", version);
      write_program (systemd_run, script);
      env = g_environ_setenv (env, "PATH", dir, TRUE);
      g_test_trap_subprocess_with_envp (NULL, (const char * const *)env, 10 * G_USEC_PER_SEC, 0);
      g_assert_cmpint (g_unlink (systemd_run), ==, 0);
      g_assert_cmpint (g_rmdir (dir), ==, 0);
      g_test_trap_assert_passed ();
    }
}

static void
test_podman_list (gconstpointer data)
{
  gboolean queued = GPOINTER_TO_INT (data);

  if (g_test_subprocess ())
    {
      g_autoptr(PtyxisContainerProvider) provider = ptyxis_podman_provider_new ();
      g_autoptr(GError) error = NULL;
      g_autoptr(PtyxisIpcContainer) container = NULL;
      GListModel *model = G_LIST_MODEL (provider);

      if (queued)
        {
          /* Dispatch the queued refresh now instead of waiting for its timer. */
          GSource *source = g_main_context_find_source_by_user_data (NULL, provider);

          g_assert_nonnull (source);
          g_source_set_ready_time (source, 0);
          while (g_list_model_get_n_items (model) == 0)
            g_main_context_iteration (NULL, TRUE);
        }
      else
        {
          gboolean updated = ptyxis_podman_provider_update_sync (PTYXIS_PODMAN_PROVIDER (provider), NULL, &error);

          g_assert_no_error (error);
          g_assert_true (updated);
        }

      g_assert_cmpuint (g_list_model_get_n_items (model), ==, 1);
      container = g_list_model_get_item (model, 0);
      g_assert_cmpstr (ptyxis_ipc_container_get_id (container), ==, "fixture");
    }
  else
    {
      g_autoptr(GError) error = NULL;
      g_auto(GStrv) env = g_get_environ ();
      g_autofree char *dir = g_dir_make_tmp ("igloo-podman-XXXXXX", &error);
      g_autofree char *podman = NULL;
      g_autofree char *flatpak_spawn = NULL;
      g_autofree char *containers = NULL;
      g_autofree char *storage = NULL;
      g_autofree char *overlay = NULL;

      g_assert_no_error (error);
      podman = g_build_filename (dir, "podman", NULL);
      flatpak_spawn = g_build_filename (dir, "flatpak-spawn", NULL);
      containers = g_build_filename (dir, "containers", NULL);
      storage = g_build_filename (containers, "storage", NULL);
      overlay = g_build_filename (storage, "overlay-containers", NULL);
      write_program (podman, "#!/bin/sh\n"
                             "[ \"$*\" = 'ps --all --format=json' ] || { echo unexpected-command; exit 1; }\n"
                             "[ \"${PODMAN_NO_PAUSE_PROCESS-}\" = 1 ] || { echo missing-PODMAN_NO_PAUSE_PROCESS; exit 1; }\n"
                             "echo '[{\"Id\":\"fixture\"}]'\n");
      /* The GNOME SDK has /.flatpak-info, so the provider uses --host. */
      write_program (flatpak_spawn, "#!/bin/sh\n"
                                    "while :; do\n"
                                    "  case \"$1\" in\n"
                                    "    --env=*) export \"${1#--env=}\" ;;\n"
                                    "    --host|--watch-bus) ;;\n"
                                    "    *) break ;;\n"
                                    "  esac\n"
                                    "  shift\n"
                                    "done\n"
                                    "exec \"$@\"\n");
      env = g_environ_setenv (env, "PATH", dir, TRUE);
      env = g_environ_setenv (env, "XDG_DATA_HOME", dir, TRUE);
      env = g_environ_unsetenv (env, "PODMAN_NO_PAUSE_PROCESS");
      g_test_trap_subprocess_with_envp (NULL, (const char * const *)env, 10 * G_USEC_PER_SEC, 0);
      g_rmdir (overlay);
      g_rmdir (storage);
      g_rmdir (containers);
      g_unlink (podman);
      g_unlink (flatpak_spawn);
      g_assert_cmpint (g_rmdir (dir), ==, 0);
      g_test_trap_assert_passed ();
    }
}

int
main (int argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_data_func ("/launch/scope/239", GINT_TO_POINTER (239), test_scope);
  g_test_add_data_func ("/launch/scope/240", GINT_TO_POINTER (240), test_scope);
  g_test_add_data_func ("/launch/scope/253", GINT_TO_POINTER (253), test_scope);
  g_test_add_data_func ("/launch/scope/254", GINT_TO_POINTER (254), test_scope);
  g_test_add_data_func ("/launch/scope/258", GINT_TO_POINTER (258), test_scope);
  g_test_add_data_func ("/launch/podman/sync", GINT_TO_POINTER (FALSE), test_podman_list);
  g_test_add_data_func ("/launch/podman/queued", GINT_TO_POINTER (TRUE), test_podman_list);
  return g_test_run ();
}
