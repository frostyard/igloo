/*
 * test-spawn-cwd.c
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

#include <glib.h>

#include "ptyxis-spawn-cwd.h"

typedef struct
{
  const char *name;
  PtyxisPreserveDirectory policy;
  const char *directory_uri;
  gboolean explicit_command;
  const char *arg0;
  const char *expected;
} SpawnCwdCase;

static void
test_spawn_cwd (gconstpointer data)
{
  const SpawnCwdCase *scenario = data;
  g_autofree char *cwd = ptyxis_spawn_dup_cwd (scenario->policy,
                                             scenario->directory_uri,
                                             scenario->explicit_command,
                                             scenario->arg0);

  g_assert_cmpstr (cwd, ==, scenario->expected);
}

int
main (int argc,
      char *argv[])
{
  static const SpawnCwdCase cases[] = {
    { "safe-fallback", PTYXIS_PRESERVE_DIRECTORY_SAFE, "file:///work/with%20space", FALSE, NULL, "/work/with space" },
    { "safe-shell", PTYXIS_PRESERVE_DIRECTORY_SAFE, "file:///work", FALSE, "/bin/sh", "/work" },
    { "safe-custom", PTYXIS_PRESERVE_DIRECTORY_SAFE, "file:///work", FALSE, "igloo-test-not-a-shell", NULL },
    { "never-fallback", PTYXIS_PRESERVE_DIRECTORY_NEVER, "file:///work", FALSE, NULL, NULL },
    { "always-custom", PTYXIS_PRESERVE_DIRECTORY_ALWAYS, "file:///work", FALSE, "igloo-test-not-a-shell", "/work" },
    { "explicit-command", PTYXIS_PRESERVE_DIRECTORY_NEVER, "file:///work", TRUE, NULL, "/work" },
    { "missing-uri", PTYXIS_PRESERVE_DIRECTORY_SAFE, NULL, FALSE, NULL, NULL },
    { "non-local-uri", PTYXIS_PRESERVE_DIRECTORY_ALWAYS, "sftp://example.invalid/work", FALSE, NULL, NULL },
  };

  g_setenv ("GIO_USE_VFS", "local", TRUE);
  g_test_init (&argc, &argv, NULL);

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autofree char *path = g_strdup_printf ("/launch/cwd/%s", cases[i].name);

      g_test_add_data_func (path, &cases[i], test_spawn_cwd);
    }

  return g_test_run ();
}
